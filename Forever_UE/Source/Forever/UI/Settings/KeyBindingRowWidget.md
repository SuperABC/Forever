# KeyBindingRowWidget.h / .cpp

`UKeyBindingRowWidget`：设置界面"操控"页的一行。`NameText`(动作中文名)、`KeySelector`(UE自带的`InputKeySelector`：点一下再按新键，Esc取消)、
`ResetButton`(恢复这一个动作的默认键，已经是默认键时禁用)、`HintText`(同一个键还绑在哪些动作上，没有时隐藏)。

- 允许单独选Shift/Alt这类修饰键(冲刺、显示鼠标默认就是它们)，只取选到的主键；不接手柄键。
- 选了新键调`UForeverKeyBindingSubsystem::SetKey`(存盘并马上重建映射)，再让`USettingsWidget::RefreshKeyBindings`整个刷新(别的行的重复提示跟着变)。
  `Setup`里给选择控件设当前键时不当成玩家改键。
- WBP：`/Game/Blueprint/UI/Settings/WBP_KeyBindingRow`(`Tools/Internal/make_settings_assets.py`生成)。`NameText`、`KeySelector`必须有，另两个可选。
