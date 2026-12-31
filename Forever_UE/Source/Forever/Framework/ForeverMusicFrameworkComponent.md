# UForeverMusicFrameworkComponent（音乐播放）

挂在`AForeverFrameworkActor`上(`GetMusicFramework()`)。组件每帧对照Core的`Player::GetMusic()`(`Core/player/music.md`)播放音轨，并把实际进度、时长和状态`Report`回Core。UE这边不接收命令，没有对外接口。

## 每帧做的事

1. `ApplyWorldVolume()`：世界声音音量变了就更新`SC_World`的混音覆盖。
2. 清理Core里已经没有的轨道(被stop了)：`StopAudio`停掉并销毁音频组件，同时清掉`playing`/`opening`里的项。
3. 对Core里每条轨道：
   - UE这边没有，或`generation`和开始播时不同 → `Start`：从Core记的`position`开始重开这条音轨；
   - 文件资产还在线程池里打开解码器时，状态报`loading`；解完就`BeginFilePlayback`开始播；打开失败报`error`；
   - 每帧按音轨的`category`从玩家设置取音量并`SetVolumeMultiplier`；
   - `paused`和已设过的不同 → `UAudioComponent::SetPaused`；
   - 进度：文件资产读`UForeverStreamSoundWave::GetPositionSeconds()`(已交出的帧数/采样率)，并用`IsFinished()`判断结尾；UE声音资产由`OnAudioPlaybackPercentNative`回调写`percent×duration`；
   - 不循环的放完了 → 停掉音频组件，状态报`ended`，进度=时长；UE资产循环时在`OnAudioFinishedNative`标记后由下一帧`Play(0)`重新播，文件资产的循环在`OnGeneratePCMAudio`里自己`Seek(0)`。
4. `music.Report(trackName, position, duration, status)`。

组件`bCanEverTick=true`且`bTickEvenWhenPaused=true`，按Esc暂停游戏时音乐照常放、进度照常回写；音频组件都是2D、`bIsUISound=true`，声音分类`SC_Track`(不受“世界声音”混音影响)。

## 两种资产

- **UE声音资产**(路径以`/`开头)：`LoadObject<USoundBase>`(只写包路径时由`UForeverVoiceSubsystem::ToObjectPath`补对象名) + `CreateSound2D`，`Play(startSeconds)`跳转；循环不靠资产自己的Looping标记，而是播完后重新`Play(0)`；时长取`GetDuration()`，无限长的资产按0记。没有音频设备(`CreateSound2D`返回空)时记为error。
- **文件**(`resource_paths`里的wav/ogg/mp3)：流式解码。`ForeverAudioDecode::ResolveResourceFile`找完整路径；缓存里有且修改时间未变时直接用原文件字节和已知总帧数，否则在线程池里读盘。线程池里打开`FForeverAudioStream`(见`Source/Forever/Player/ForeverAudioStream.md`)、总帧数一并解出，并跳到起始帧；每条音轨同时最多一个`opening`任务，`generation`变了会换掉旧任务。打开完成后在游戏线程建`UForeverStreamSoundWave`交给音频组件播；不会把整首PCM解进内存。

### UForeverStreamSoundWave

继承`USoundWaveProcedural`，`OnGeneratePCMAudio`在音频线程按需求的帧数从`FForeverAudioStream`解PCM：

- 进度=累计交出的帧数(`frameCursor`)/采样率，精确；
- 跳转不在音频线程做：`Start`时在线程池里就把解码器跳到起始帧，`generation`变化时整条重建声音对象，和Core的generation语义一致；
- 暂停时音频线程不来取，游标自然停住；
- 循环时读到结尾`Seek(0)`继续解；不循环时读到结尾置`bFinished`，之后只返回0(引擎补静音)，由组件看到`IsFinished()`后停掉并报`ended`；
- `Duration`设成`INDEFINITELY_LOOPING_DURATION`：给真实时长的话音频组件会按自己的播放时间提前停，从中间开始时会对不上。

## 压缩文件缓存

按完整路径缓存原文件字节、修改时间和总帧数(MP3的总帧数要扫描一遍才知道，记下来下次打开不用再扫)。文件修改时间变了就重新读。总字节数上限`maxCachedBytes`(默认64MB)，超过时按`lastUsed`淘汰最久不用的项；正在放的解码器自己持有原文件字节的一份，缓存淘汰了也照常放完。找不到文件、读不了、解码失败、缺少声音资产都只警告一次(`warned`)。

## 音量

- **音轨**：每帧按Core音轨的`Track::category`(如手机app放的是`phone`，见`Core/player/music.md`的“声音类别”)从玩家设置取音量，写`UAudioComponent::SetVolumeMultiplier`，所以拖设置界面的音量条时正在放的歌马上变。音轨组件的`SoundClassOverride`是`SC_Track`，不受下面世界混音影响。
- **其余声音**(音效、载具、对话语音等不走音轨的)：没有各自的声音分类时走项目默认的`SC_World`(`DefaultEngine.ini`的`[/Script/Engine.AudioSettings]`)。这里看“世界声音”音量是否变了，变了就用`SM_Volume`对`SC_World`调`SetSoundMixClassOverride(..., volume, 1, 0, true)`，第一次顺带`PushSoundMixModifier`，实时生效。
- 三个资产`/Game/Asset/Core/Sound/Class/SC_Track`、`SC_World`、`SM_Volume`在第一次用到时运行时`LoadObject`(不在构造函数里用ConstructorHelpers，避免被CDO常驻、妨碍资产生成工具重建)。缺了只警告，音量设置不完整。
- 设置见`Source/Forever/Settings/ForeverGameUserSettings.md`。

## 构建依赖

`Forever.Build.cs`：`dr_libs`(MP3)、`VorbisAudioDecoder`(OGG)、`AudioExtensions`(继承`USoundWaveProcedural`链接要用)。

## 依赖关系

- 依赖：Core `player/music.h`/`player/player.h`、`Player/ForeverAudioDecode`、`Player/ForeverAudioStream`、`Player/ForeverVoiceSubsystem`(`ToObjectPath`)、`Settings/ForeverGameUserSettings`、`AForeverFrameworkActor`。
- 被谁依赖：`AForeverFrameworkActor`持有并Tick该组件；没有其它Component直接调用它。
