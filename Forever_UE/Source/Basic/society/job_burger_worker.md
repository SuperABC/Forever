# job_burger_worker.h / job_burger_worker.cpp

## 职责

`BurgerWorkerJob`(`job_burger_worker`)：汉堡厂工人(2026-12-08，由原来三种工坊共用的`job_factory_worker`拆出来)，只由`organization_burger_factory`给`room_burger_factory`房间配。

## 关键设计

- **脚本驱动**：上下班(8点上班17点下班)、组织派的送货任务回来后的加班处理都在`Resource/Story/job_burger_worker.script`里；到岗后多一个"制作汉堡"选项(汉堡店小游戏，按得分额外发工资)。`SetProperty`只设`milestoneNames`，`DailyPlan`留空，见`Core/society/job.md`。
- `GetName()`全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`society/job_mod.h`、`story/change.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(`organization_burger_factory`存在依赖它)。
