# job_market_saler.h / job_market_saler.cpp

## 职责

`MarketSalerJob`(`job_market_saler`)：超市收银员(2026-12-11从`job_shop_saler`独立出来)，`organization_market`给超市大厅`room_market`配的岗位。脚本`Resource/Story/job_market_saler.script`：9点上班、18点下班，到岗后给员工加"购买汉堡"选项，玩家点它`open_shop`买超市里的货。

## 关键设计

- 同`job_shop_saler`：`SetProperty`只设`milestoneNames`，`DailyPlan`留空，上下班全在脚本里。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/job_mod.h`、`story/change.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册；`organization_market`按id配岗。
