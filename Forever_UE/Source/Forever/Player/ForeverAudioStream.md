# ForeverAudioStream.h / .cpp

`FForeverAudioStream`：音乐的流式解码器(2026-12-17)。持有压缩的整个文件(`FForeverAudioBytes`，几MB，多个解码器共用)，要多少解多少
(16位有符号PCM，声道交错)，不把整首解进内存。`Open(bytes, 扩展名, 已知总帧数, error)`，然后`Read(out, 帧数)`/`Seek(帧)`。只支持单声道/立体声。

| 格式 | 做法 |
|---|---|
| `.wav` | 只接受16位PCM，数据段按游标直接拷 |
| `.ogg` | 引擎`FVorbisAudioInfo`：`ReadCompressedData`按块解，`SeekToFrame`跳转，总帧数来自文件头 |
| `.mp3` | 引擎dr_libs的`FMP3Decoder`逐帧解(先跳过ID3v2标签)，解出的一帧放在pending里慢慢给。跳转=`Reset`后从头解到目标帧。总帧数要整首扫一遍(只数不存)，`Open`给了已知总帧数就不扫 |

- 一个解码器同一时间只给一个线程用：`UForeverMusicFrameworkComponent`在线程池里`Open`并跳到起始位置，之后只在音频线程里(`UForeverStreamSoundWave::OnGeneratePCMAudio`)读；
  循环回到开头的`Seek(0)`很快。
- OGG要先在游戏线程调过`ForeverAudioDecode::EnsureDecodersLoaded`。
- 对话语音很短，仍用`ForeverAudioDecode`整段解码。UE测试components套件对比了两者：总帧数一致，跳到中间读的数据和整段解码同一位置完全一样。
