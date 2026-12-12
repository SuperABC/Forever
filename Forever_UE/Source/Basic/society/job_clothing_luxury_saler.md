# job_clothing_luxury_saler.h / job_clothing_luxury_saler.cpp

## 职责

`LuxuryClothingSalerJob`(`job_clothing_luxury_saler`)：高档服装店员(2026-12-12)，`organization_clothing_luxury`给`room_clothing_luxury`配的岗位。脚本`Resource/Story/job_clothing_luxury_saler.script`：10点上班、16点下班(2026-12-12用户定)，到岗后给员工加"购物"选项，玩家点它`open_shop`买店里的高档服装。

## 关键设计

- 同`job_restaurant_waiter`：`SetProperty`只设`milestoneNames`，`DailyPlan`留空，上下班全在脚本里(计时器+`npc_navigate`)。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/job_mod.h`、`story/change.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册；`organization_clothing_luxury`按id配岗。
