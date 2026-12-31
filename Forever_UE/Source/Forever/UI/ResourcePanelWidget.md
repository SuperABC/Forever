# ResourcePanelWidget.h / ResourcePanelWidget.cpp

## 职责

`UResourcePanelWidget`：配置界面的**Resource screen**。新开局的地图长宽两个下拉框，加上资源文件夹列表(`Config::AddResourcePath`)。

## 关键设计

- 只管资源文件夹；`.script`列表在`StoryPanelWidget`。一个资源文件夹同时覆盖`.layout`和`.script`(见`config.md`)。
- `ScrollBox`+`PathRowWidget`模式：`RefreshRows`重建列表，`AddResourceButton`弹文件夹对话框添加；行间距用`ScrollBoxUtils`。
- **地图长宽在WBP里摆**(2026-12-17)，C++按名字绑定(`BindWidgetOptional`，没摆不影响蓝图编译)：`MapWidthCombo`、`MapHeightCombo`(ComboBoxString)，
  新开局的地图宽/长，选项由C++填128/256/512/1024(WBP里不用加选项)，当前值取`AForeverFrameworkActor::GetNewMapSize`(没配置是默认1024)；
  玩家改了才`SetMapSize`(刷新显示时的`Direct`选择不算)。只影响开始新游戏，读档用存档里的地图。改的是内存里的`Config`，开始游戏/保存配置时写回config.json；
  读取另一份配置后`ConfigMenuWidget`调`RefreshRows`跟着刷新。截屏路径、默认存档路径不是配置，在设置界面(`UI/Settings/SettingsWidget.md`)。

## 依赖关系

- 依赖：`PathRowWidget`、`ScrollBoxUtils`、`ForeverConfigBridgeSubsystem`(地图长宽的读写)。
- 被谁依赖：`ConfigMenuWidget.cpp`。
