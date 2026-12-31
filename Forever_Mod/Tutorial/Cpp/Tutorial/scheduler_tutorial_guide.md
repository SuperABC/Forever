# scheduler_tutorial_guide.h / scheduler_tutorial_guide.cpp

## 职责

`TutorialGuideScheduler`(`scheduler_tutorial_guide`)：新手教学向导林夏专用的Scheduler。`tutorial.script`开场用`spawn_npc`的`scheduler`字段显式指定它。

## 关键设计

- `milestoneNames={"tut_guide"}`(`Forever_Mod/Tutorial/Resource/tut_guide.script`)：不带Basic的`schedule_empty`(每个市民身上的"测试"/"显示路线"选项、死后4秒复活回家)和`citizen_common`(受伤逃跑、党代会)。所以林夏挨打不跑，只指责玩家；被打死会更严厉地指责并复活，复活后`npc_teleport`到全局变量`tut_guide_room`(`tutorial.script`每次安排她的位置时同步写)。
- `GetPower()`返回0：`Populace::PickSchedulerId`按权重建CDF，权重0的永远抽不到，开局和人口变化里新增的市民都不会用它(id按字典序排在`scheduler_basic`之后，roll=0的边界也落不到它)。
- `DailyPlan`为空：没有日程，脚本靠`npc_teleport`把她送到下一个教学地点。
- `GetName()`全局唯一：static计数器+id，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`Dependence/populace/scheduler_mod.h`。
- 被谁依赖：`mod_tutorial.cpp`注册；`config_tutorial.json`的`scheduler_mods`启用；`tutorial.script`的`spawn_npc`(林夏)指定。
