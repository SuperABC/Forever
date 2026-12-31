# job_bookseller.h / job_bookseller.cpp

## 职责

`BooksellerJob`(`job_bookseller`)：书店店员(2026-12-11)，`organization_bookstore`给`room_bookstore`配的岗位。脚本`Resource/Story/job_bookseller.script`：9点上班、18点下班，到岗后给员工加"购物"选项，玩家点它`open_shop`买店里的书。

## 关键设计

- 同`job_restaurant_waiter`：`SetProperty`只设`milestoneNames`，`DailyPlan`留空，上下班全在脚本里(计时器+`npc_navigate`)。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/job_mod.h`、`story/change.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册；`organization_bookstore`按id配岗。
