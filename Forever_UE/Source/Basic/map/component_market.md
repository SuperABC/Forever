# component_market.h / component_market.cpp

## 职责

`MarketComponent`(`component_market`)：超市的组件(2026-12-11从`component_shop`独立出来)，无字段、无逻辑。`building_commerce_low`的超市把大厅`room_market`、后排仓库`room_warehouse`、地下停车场都放进同一个`component_market`，`organization_market`认领它。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_low`(存在依赖)；`organization_market`认领。
