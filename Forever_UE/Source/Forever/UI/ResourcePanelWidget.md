# ResourcePanelWidget.h / ResourcePanelWidget.cpp

## 职责

`UResourcePanelWidget`：配置界面的**Resource screen**。最上面三行设置：截屏路径、默认存档路径、新开局的地图长宽；下面是资源文件夹列表(`Config::AddResourcePath`)。

## 关键设计

- 只管资源文件夹；`.script`列表在`StoryPanelWidget`。一个资源文件夹同时覆盖`.layout`和`.script`(见`config.md`)。
- `ScrollBox`+`PathRowWidget`模式：`RefreshRows`重建列表，`AddResourceButton`弹文件夹对话框添加；行间距用`ScrollBoxUtils`。
- **三项设置的控件在WBP里摆**(2026-12-17)，C++按名字绑定，全是`BindWidgetOptional`(没摆的那项不生效，不影响蓝图编译)：
  - `ScreenshotPathText`(TextBlock)、`PickScreenshotButton`、`ResetScreenshotButton`：截屏路径(`screenshot_path`)，拍照存放的文件夹。
    没设置显示默认的`<项目>/Saved/Photos`；选择=弹文件夹对话框，恢复默认=清空。
  - `SavePathText`、`PickSaveButton`、`ResetSaveButton`：默认存档路径(`save_path`)，只是点保存游戏时对话框一打开所在的文件夹，
    实际存到哪由玩家选；没设置由系统对话框决定。
  - `MapWidthCombo`、`MapHeightCombo`(ComboBoxString)：新开局的地图宽/长，选项由C++填128/256/512/1024(WBP里不用加选项)，
    当前值取`AForeverFrameworkActor::GetNewMapSize`(没配置是默认1024)；玩家改了才`SetMapSize`(刷新显示时的`Direct`选择不算)。
    只影响开始新游戏，读档用存档里的地图。
  - 这些都改内存里的`Config`，和其它配置一样在开始游戏/保存配置时写回config.json；读取另一份配置后`ConfigMenuWidget`调`RefreshRows`，
    三项跟着新配置刷新。不进存档。

## 依赖关系

- 依赖：`PathRowWidget`、`ScrollBoxUtils`、`ForeverConfigBridgeSubsystem`(截屏/存档路径、地图长宽的读写)。
- 被谁依赖：`ConfigMenuWidget.cpp`。
