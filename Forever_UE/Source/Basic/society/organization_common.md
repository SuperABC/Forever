# organization_common.h / organization_common.cpp

## 职责

各组织(`organization_*.cpp`)共用的岗位计划调整和股本增发规则：`DistressIssue`(缺钱增发)、`PlannedCount`/`AdjustPlan`(按房间容量调整岗位计划)、`Distress`(账户吃紧判定)、`HeadcountDelta`(按月度状态算扩招/裁员人数)。

## 关键设计

- `DistressIssue`：账户为正但低于初始资金的30%时，增发现有总股数的20%，总股本不超过初始发行量的4倍。
- `AdjustPlan`：把某类岗位的计划人数整体加/减`steps`条，轮流从计划人数最少/最多的房间加/减，每个房间夹在`容量×minPercent%`~`容量×maxPercent%`之间，只在计划里已有该岗位的房间里调整。各组织在自己的`MonthlySettle`里传入自己的百分比下限/上限。
- `HeadcountDelta`：账户低于初始资金30%(`Distress`)时裁计划人数的10%(至少1人)；否则在岗位满员时，当月利润高于一个月人力成本的5%或账户余额高出初始资金的部分超过一个月人力成本，就扩计划人数的20%(至少1人)，新增人手一个月的工资不超过当月利润的50%与账户盈余1/12中的较大者。
- 阈值常量(`kDistressBalancePercent`等)在本文件里。

## 依赖关系

- 依赖：`society/organization_mod.h`。
- 被谁依赖：各`organization_*.cpp`。
