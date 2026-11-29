# app_tutorial.h / app_tutorial.cpp

## 职责

`TutorialApp`(`app_tutorial`，手机桌面显示"新手教程")：新手教学专用的手机App，按场景分组的按键表和各系统简介，给玩家随时查。只在`Forever_Mod/Tutorial`里，因为内容是写给新手教学的。

## 关键设计

- 结构照抄`Forever_UE/Source/Basic/player/app_notes`：目录页(上下键/回车或鼠标点一行)→详情页(`Back`回目录，目录页`Back`不做事交给`Phone`)，`Refresh`停在离开前的页面。
- 页面内容硬编码在`Init`里(步行与视角/手机背包地图/暂停与存档/战斗/开车与停车/公共交通/船与游泳/生活)。按键照UE层默认按键写(`ForeverKeyBindingSubsystem`/`Resource/Config/KeyBindings.ini`)，默认键或玩法改了要同步这里。
- 详情页正文按画布宽度自动折行(`WrapText`，按UTF-8字符切，`StringWidth`量宽度，`\n`强制换行)；超过一屏时上下键滚动(`scroll`/`maxScroll`)，底部提示行随之变化。
- 字号同`app_notes`：标题`height/17`，内容`height/23`。
- `GetName()`全局唯一：static计数器+id，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`Dependence/player/app_mod.h`、`Dependence/player/canvas.h`。
- 被谁依赖：`mod_tutorial.cpp`注册(`GetModApps`/`RegisterModApps`/`FinishModApps`)；`config_tutorial.json`的`app_mods`启用。
