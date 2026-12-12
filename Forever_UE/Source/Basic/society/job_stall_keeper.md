# job_stall_keeper.h / job_stall_keeper.cpp

## 职责

`StallKeeperJob`(`job_stall_keeper`)：摊主(2026-12-09)，`organization_stall`给`room_stall`配的岗位，每个摊位一个。

## 关键设计

- 照`job_shop_saler`：上下班和玩家交互都在`Resource/Story/job_stall_keeper.script`里，`SetProperty`只设`milestoneNames`，`DailyPlan`留空。
- **下午4点出门去摊位，晚上11点回家**(用户定，2026-12-12下班从12点改成11点)：计时器`leave_home` 16:00、`leave_work` 23:00。到岗(`npc_arrive`)后给摊主加「购买汉堡」选项，玩家点了`open_shop`弹商店界面(卖的是这个摊位组织的库存)，下班时移除。
- `GetName()`必须全局唯一：static计数器+id+现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`society/job_mod.h`。
- 被谁依赖：`basic.cpp`注册；`StallOrganization::DesignJobsForRoom`按id配岗；`Core/society/job.h`消费。
