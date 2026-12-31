# job_phone_repairer.h / job_phone_repairer.cpp

## 职责

`PhoneRepairerJob`(`job_phone_repairer`)：手机维修工(2026-12-11)，`organization_phone`给`room_phone`配的岗位。脚本`Resource/Story/job_phone_repairer.script`：13点上班、21点下班(2026-12-12用户定)，没有玩家交互选项。

## 关键设计

- 同`job_restaurant_waiter`：`SetProperty`只设`milestoneNames`，`DailyPlan`留空，上下班全在脚本里(计时器+`npc_navigate`)。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/job_mod.h`、`story/change.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册；`organization_phone`按id配岗。
