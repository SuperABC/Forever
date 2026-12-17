# ForeverGameUserSettings.h / .cpp

## 职责

`UForeverGameUserSettings`：玩家设置。派生自UE标准的`UGameUserSettings`，在`Config/DefaultEngine.ini`的`[/Script/Engine.Engine]`里登记成
`GameUserSettingsClassName`，引擎启动时自动读进内存(`UForeverGameUserSettings::Get()`取)。和config.json、存档都无关，换配置、读档都不变。

## 存在哪

`GameUserSettings.ini`：编辑器里(含`-game`)是`Forever_UE/Saved/Config/WindowsEditor/`，打包版是`%LOCALAPPDATA%/Forever/Saved/Config/Windows/`。
setter只改内存，改完调`SaveSettings()`写盘：设置界面每次改完调，滑条松手才调；键位由`UForeverKeyBindingSubsystem`改完自己写盘。

## 内容

| 分类 | 字段 | 说明 |
|---|---|---|
| 文件 | `screenshotPath` | 拍照存放的文件夹，空=默认`<项目Saved>/Photos`(`GetScreenshotFolder`给实际用的)。`UForeverWeaponComponent`每次拍照现读 |
| 文件 | `savePath` | 点保存游戏时文件对话框一打开所在的文件夹，空=系统决定；实际存到哪由玩家选(`UForeverSaveSubsystem::SaveWithDialog`) |
| 操控 | `keyOverrides` | 玩家改过的键(动作名→键)，没改的用`UForeverKeyBindingSubsystem`表里的默认键 |
| 操控 | `mouseSensitivity`、`bInvertMouseY` | 鼠标视角灵敏度(0.2~3，默认1)和Y轴反转，只作用于鼠标(步行角色`MouseLook`、载具`InputMouseLook`经`ApplyMouseLook`换算)，手柄不受影响 |
| 声音 | `soundVolumes` | 每个声音类别的音量(0~1，默认1) |

## 声音类别

`GetSoundCategories()`是设置界面"声音"页列出的类别表：`world`(世界声音)、`phone`(手机声音)。id对应Core音轨的`category`(`Core/player/music.md`"声音类别"：
手机app放的歌是`phone`，其余是空)。`GetSoundVolume(category)`：空串和不在表里的都按`world`。以后加类别在表里加一行，界面自动多一个音量条。
音量怎么作用到声音上见`Framework/ForeverMusicFrameworkComponent.md`"音量"。

## 依赖关系

- 依赖：引擎`UGameUserSettings`。
- 被谁依赖：`UForeverKeyBindingSubsystem`(键位改动)、`AForeverCharacter`/`AVehicleElement`(鼠标视角)、`UForeverWeaponComponent`(截屏路径)、
  `UForeverSaveSubsystem`(默认存档路径)、`UForeverMusicFrameworkComponent`(音量)、设置界面(`UI/Settings/SettingsWidget.md`)。
