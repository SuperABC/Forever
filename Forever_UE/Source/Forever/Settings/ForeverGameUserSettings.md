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
| 画面 | 引擎的`ScalabilityQuality`(`[ScalabilityGroups]`的`sg.*`) | 画质档位，见下面"画质" |
| 文件 | `screenshotPath` | 拍照存放的文件夹，空=默认`<项目Saved>/Photos`(`GetScreenshotFolder`给实际用的)。`UForeverWeaponComponent`每次拍照现读 |
| 文件 | `savePath` | 点保存游戏时文件对话框一打开所在的文件夹，空=系统决定；实际存到哪由玩家选(`UForeverSaveSubsystem::SaveWithDialog`) |
| 操控 | `keyOverrides` | 玩家改过的键(动作名→键)，没改的用`UForeverKeyBindingSubsystem`表里的默认键 |
| 操控 | `mouseSensitivity`、`bInvertMouseY` | 鼠标视角灵敏度(0.2~3，默认1)和Y轴反转，只作用于鼠标(步行角色`MouseLook`、载具`InputMouseLook`经`ApplyMouseLook`换算)，手柄不受影响 |
| 声音 | `soundVolumes` | 每个声音类别的音量(0~1，默认1) |

## 画质

`GetGraphicsQuality`/`SetGraphicsQuality`：0低 1中 2高 3史诗 4电影，就是引擎Scalability的整体档位(各画质组同一档)，每一档对应引擎`BaseScalability.ini`里的一组控制台变量。
默认史诗(引擎`FQualityLevels::SetDefaults`)。`SetGraphicsQuality`改各组后马上`ApplyNonResolutionSettings`生效，但**不改分辨率比例**(`ResolutionQuality`保持原值，屏幕百分比仍按项目默认，TSR上采样)，
所以判断当前档位也不看它(引擎自己的`GetOverallScalabilityLevel`要求分辨率比例也对应那一档，这里不用)。

**画质跟着档位走，项目不另外写死画质相关的控制台变量**(2026-12-19，用户定)：原来`DefaultEngine.ini`的`[SystemSettings]`写死了Lumen屏幕探针密度8(等于电影档的值，优先级还高于档位，选什么档都降不下来)
和时间累积30帧，天空组件的后处理体积写死Lumen刷新速度3，都已删掉。现在史诗档的探针密度回到16；想要原来的画面选"电影"。以后要调某一档的具体值写进`Config/DefaultScalability.ini`的对应段，不要写`[SystemSettings]`。

## 声音类别

`GetSoundCategories()`是设置界面"声音"页列出的类别表：`world`(世界声音)、`phone`(手机声音)。id对应Core音轨的`category`(`Core/player/music.md`"声音类别"：
手机app放的歌是`phone`，其余是空)。`GetSoundVolume(category)`：空串和不在表里的都按`world`。以后加类别在表里加一行，界面自动多一个音量条。
音量怎么作用到声音上见`Framework/ForeverMusicFrameworkComponent.md`"音量"。

## 依赖关系

- 依赖：引擎`UGameUserSettings`。
- 被谁依赖：`UForeverKeyBindingSubsystem`(键位改动)、`AForeverCharacter`/`AVehicleElement`(鼠标视角)、`UForeverWeaponComponent`(截屏路径)、
  `UForeverSaveSubsystem`(默认存档路径)、`UForeverMusicFrameworkComponent`(音量)、设置界面(`UI/Settings/SettingsWidget.md`)。
