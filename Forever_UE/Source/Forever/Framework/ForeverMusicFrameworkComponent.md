# UForeverMusicFrameworkComponent（音乐播放）

挂在`AForeverFrameworkActor`上(`GetMusicFramework()`)。每帧对照Core的`Player::GetMusic()`(`Core/player/music.md`)播放音乐，
并把实际进度/时长/状态`Report`回Core。UE这边不接收命令，没有对外接口。

## 每帧做的事

1. "世界声音"音量变了就更新混音(见下面"音量")。
2. Core里已经没有的轨道(被stop了)：停掉并销毁音频组件。
3. 每条Core轨道：
   - UE这边没有，或者`generation`和开始播时不同 → `Start`：从Core记的`position`开始；
   - 文件资产还在等解码 → 状态报`loading`；解完就开始播；解码失败报`error`；
   - `paused`和已经设过的不一样 → `UAudioComponent::SetPaused`；
   - 回写进度：文件资产读`UForeverPcmSoundWave`的游标，UE资产用`OnAudioPlaybackPercent`×时长；
   - 不循环的放完了 → 停掉音频组件，状态报`ended`，进度=时长。

一律2D、`bIsUISound=true`，组件`bTickEvenWhenPaused`：按Esc暂停游戏时音乐照常放，进度照常回写。

## 两种资产

- **UE声音资产**(`/`开头)：`LoadObject<USoundBase>`(路径补全用`UForeverVoiceSubsystem::ToObjectPath`) + `CreateSound2D`，
  `Play(startTime)`跳转；循环不靠资产自己的Looping，而是在`OnAudioFinished`里重新`Play(0)`；时长取`GetDuration()`(无限长的报0)。
- **文件**(resource_paths里的wav/ogg/mp3)：**流式解码**(2026-12-17)。`ForeverAudioDecode::ResolveResourceFile`找完整路径，线程池里读盘(压缩文件缓存里有就不读)、
  打开`FForeverAudioStream`(见`Source/Forever/Player/ForeverAudioStream.md`)并跳到起始位置，状态先报`loading`(每条音轨一个`opening`任务，generation变了直接换掉)；
  好了交给`UForeverStreamSoundWave`播。不把整首解进内存。

### UForeverStreamSoundWave

继承`USoundWaveProcedural`，`OnGeneratePCMAudio`(音频线程)要多少帧就从解码器里解多少：
- 进度 = 已经交出去的帧数/采样率，精确；
- 跳转不在这里做，而是整条重新开始(新的声音对象、新的解码器，起始跳转在线程池里做好)，和Core的generation语义一致；
- 暂停时音频线程不来取，进度自然停住；
- 循环时读到结尾`Seek(0)`接着解；不循环时读到结尾置`IsFinished()`，之后只返回0(引擎补静音)，由组件停掉。

`Duration`设成`INDEFINITELY_LOOPING_DURATION`：给真实时长的话音频组件会按自己算的播放时间提前停(跳转后从中间开始就对不上)。

## 压缩文件缓存

按完整路径缓存原文件字节和总帧数(MP3的总帧数要整首扫一遍才知道，记下来下次打开不用再扫)，文件修改时间变了重新读。
总字节数上限`maxCachedBytes`(默认64MB，压缩的一首约3~10MB)，超了按最近使用淘汰(正在放的解码器自己持有一份，淘汰了照常放完)。
找不到文件/加载不到资产/解码失败只警告一次(`warned`)。

## 音量(2026-12-17)

- **音轨**：每帧按Core音轨的声音类别(`Track::category`，手机app放的是`phone`，见`Core/player/music.md`"声音类别")从玩家设置取音量，
  `SetVolumeMultiplier`，所以拖设置界面的音量条正在放的歌马上变。音轨的音频组件声音分类是中性的`/Game/Asset/Sound/Class/SC_Track`，不受下面的混音影响。
- **其余声音**(音效、载具、对话语音……不走音轨的)：没指定声音分类，都归项目默认声音分类`SC_World`(`DefaultEngine.ini`的`[/Script/Engine.AudioSettings]`)。
  这里每帧看"世界声音"音量变没变，变了就用混音`SM_Volume`对`SC_World`设覆盖(`SetSoundMixClassOverride`，第一次顺带`PushSoundMixModifier`)，实时生效。
- 三个资产由`Tools/Internal/make_settings_assets.py`生成，运行时`LoadObject`(不在构造函数里用ConstructorHelpers)。缺了只警告，音量设置不完整。
- 设置见`Source/Forever/Settings/ForeverGameUserSettings.md`。

## 构建依赖

`Forever.Build.cs`：`dr_libs`(MP3)、`VorbisAudioDecoder`(OGG)、`AudioExtensions`(继承`USoundWaveProcedural`链接要用)。
