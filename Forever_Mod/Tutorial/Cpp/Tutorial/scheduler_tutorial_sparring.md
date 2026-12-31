# scheduler_tutorial_sparring.h / scheduler_tutorial_sparring.cpp

## 职责

`TutorialSparringScheduler`(`scheduler_tutorial_sparring`)：新手教学练枪陪练(周强、吴明)专用的Scheduler。`tutorial.script`的`tut_park_leave`用`spawn_npc`的`scheduler`字段显式指定它。

## 关键设计

- `milestoneNames={"tut_sparring"}`(`Forever_Mod/Tutorial/Resource/tut_sparring.script`)：被打倒4现实秒后`npc_revive`，再`npc_teleport`回`$$tut_parking`(主线记录的练枪停车场)。
- 不带Basic的`schedule_empty`：它的复活是传送回`"home"`，陪练生成时没有家，传送失败，人就不再出现(2026-11-30 改成专用Scheduler的原因)。也就没有"测试"/"显示路线"选项。
- 不带`citizen_common`：挨打不逃跑，像靶子一样站着。
- `GetPower()`返回0、`DailyPlan`为空、`GetName()`全局唯一，同`scheduler_tutorial_guide.md`。

## 依赖关系

- 依赖：`Dependence/populace/scheduler_mod.h`。
- 被谁依赖：`mod_tutorial.cpp`注册；`config_tutorial.json`的`scheduler_mods`启用；`tutorial.script`的`spawn_npc`(周强/吴明)指定。
