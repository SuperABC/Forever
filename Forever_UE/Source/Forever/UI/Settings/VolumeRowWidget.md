# VolumeRowWidget.h / .cpp

`UVolumeRowWidget`：设置界面"声音"页的一行。`NameText`(声音类别名)、`VolumeSlider`(0~1，步长0.01)、`ValueText`(百分比)。
拖动时只改内存里的`UForeverGameUserSettings`音量，音乐组件每帧按它设音量，所以正在放的声音马上跟着变；松手(鼠标/手柄捕获结束)才写盘。
WBP：`/Game/Blueprint/UI/Settings/WBP_VolumeRow`(`Tools/Internal/make_settings_assets.py`生成)。`NameText`、`VolumeSlider`必须有。
