# SampleScheduler(scheduler_sample)

## 职责
给市民指定自制人物模型的日程 mod：验证外部 mod 能用**自己插件里的骨骼网格和骨架资产**当市民外观，不依赖主程序 `/Game` 下的任何资产。文件:`scheduler_sample.h`、`scheduler_sample.cpp`、`mod_sample.cpp`(导出函数)。

## 关键设计
- **外观**：`SetCitizen(female, born)` 里按性别填 `avatar`——男 `/Sample/Human/Mesh/SKM_Human_Male`，女 `/Sample/Human/Mesh/SKM_Human_Female`。主程序看到 avatar 是骨骼网格，核对骨骼名和父子关系与它的人物骨架一致后，直接拿它当角色、不显示头像方块(`Forever_UE/Source/Forever/Player/ForeverCharacter.md`"身体")。这两个网格不带物理资产(2026-12-23，导入时自动生成的那份倒地太僵硬，已删)，被打死倒地时主程序借默认身体的。
- **模型**：用 `Forever_UE/Tools/Internal/Human` 生成，`HUMAN_PROJECT=sample` 导入到本插件(`UE/Sample/Plugins/Sample/Content/Human`)，骨架是插件里自己的 `SK_Human`，材质、贴图、物理资产也都在插件里。
- **其它基础属性都不指定**：性别、生日由人口系统定；成年身高体重由主程序按性别的标准值随机。
- **行为**：`milestoneNames = { "citizen_common" }`，只有所有市民共用的基础反应；没有 `schedule_empty.script` 里测试用的对话选项和复活。`DailyPlan` 留空。
- **权重** `GetPower()` 返回 1，和 `scheduler_basic` 一样；两个都启用时市民各占约一半(一半小白人加头像方块，一半自制模型)。
- `GetName()` 现拼 `SampleScheduler<id>`；计数器通过 `GetInstanceCounter`/`SetInstanceCounter` 参与存档。

## 依赖关系
- 依赖:`Dependence` 的 `scheduler_mod`/`scheduler_factory`；脚本 `citizen_common`(主程序 `Resource/Story`)。
- 被依赖:各带 Sample 的 config 的 `scheduler_mods`。
