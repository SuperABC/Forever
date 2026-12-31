# SettingsWidget.h / .cpp

## 职责

`USettingsWidget`：设置界面。菜单根界面(`UConfigMenuWidget`)和暂停界面(`UPausePanelWidget`)的`SettingsButton`弹出：`USettingsWidget::Open(owner, 类, 关闭回调)`
创建并加到视口最上层(ZOrder 1000)，关闭(关闭按钮或Esc)后从视口移除并调关闭回调(暂停界面用它把键盘焦点拿回去)。从暂停界面打开时游戏保持暂停。
同一时间只有一个：已经开着时再点"设置"只把焦点给它。界面自己设成`Visible`(铺满屏幕都接鼠标)，打开期间点不到下面界面的按钮。
设置都在`UForeverGameUserSettings`里(见`Settings/ForeverGameUserSettings.md`)，每次改完写盘。

## 四个标签

`TabSwitcher`(WidgetSwitcher)的子页顺序：0画面 1操控 2文件 3声音，打开时显示"操控"。

- **画面**：`GraphicsQualityCombo`(下拉框)：画质档位 低/中/高/史诗/电影，选项C++填，选了马上生效并写盘(`UForeverGameUserSettings::SetGraphicsQuality`)。各组不在同一档(手改过ini)时多一项"自定义"只用来显示。
- **操控**：
  - `KeyBindingList`：`UForeverKeyBindingSubsystem::GetBindings()`的每个动作一行`KeyBindingRowClass`(`UKeyBindingRowWidget`)，每组(步行/载具/交互/界面/测试)前面一行组名。
    同一个键还绑在别的动作上时，行尾提示"与×××相同"(允许重复，比如空格既是跳跃又是手刹)。改了一个键整个列表刷新一遍；`RefreshKeyBindings`重建前记住焦点是否还在列表里，重建后把焦点还给设置界面根Widget，否则被删掉的`InputKeySelector`会把焦点带走、根Widget的`NativeOnKeyDown`收不到Esc。Esc关闭的优先级在按键选择控件等新键时仍让它自己先接走取消选择。
  - `ResetAllKeysButton`：全部恢复默认。
  - `MouseSensitivitySlider`/`MouseSensitivityText`：鼠标灵敏度，滑条范围C++设成0.2~3，拖的时候马上生效，松手写盘；`InvertMouseYCheck`：Y轴反转。
- **文件**：`ScreenshotPathText`+`PickScreenshotButton`+`ResetScreenshotButton`(截屏路径)，`SavePathText`+`PickSaveButton`+`ResetSaveButton`(默认存档路径)。
  "选择"弹文件夹对话框，"恢复默认"清空。
- **声音**：`VolumeList`：`UForeverGameUserSettings::GetSoundCategories()`的每个类别一行`VolumeRowClass`(`UVolumeRowWidget`)。

## 控件和WBP

WBP是`/Game/Blueprint/UI/Settings/WBP_Settings`(另有`WBP_KeyBindingRow`、`WBP_VolumeRow`)，由`Tools/Internal/make_settings_assets.py`生成(UE默认样式)，可以在编辑器里手工调
(重新跑脚本会覆盖)。C++按名字绑定：`TabSwitcher`、四个标签按钮`GraphicsTabButton`/`ControlsTabButton`/`FilesTabButton`/`AudioTabButton`、`CloseButton`必须有，
`GraphicsQualityCombo`和其余都是`BindWidgetOptional`，没摆的那项就不生效。`KeyBindingList`、`VolumeList`可以是任意能装子控件的面板(滚动框/竖排框)。
`KeyBindingRowClass`/`VolumeRowClass`在WBP类默认值里填(生成脚本已填)，空时运行时加载默认的两个行WBP。`Open`的类为空时加载`kDefaultClassPath`(WBP_Settings)。

## 依赖关系

- 依赖：`KeyBindingRowWidget`、`VolumeRowWidget`、`Input/ForeverKeyBindingSubsystem`、`Settings/ForeverGameUserSettings`、`Mod/ForeverConfigBridgeSubsystem`(选文件夹对话框)。
- 被谁依赖：`UI/ConfigMenuWidget`、`UI/PausePanelWidget`(`SettingsButton`，类默认值`SettingsWidgetClass`可换)。
