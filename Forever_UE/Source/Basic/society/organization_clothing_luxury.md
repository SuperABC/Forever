# organization_clothing_luxury.h / organization_clothing_luxury.cpp

## 职责

`LuxuryClothingOrganization`(`organization_clothing_luxury`)：高档服装店(2026-12-12)，认领1个`component_clothing_luxury`，在`room_clothing_luxury`里配`job_clothing_luxury_saler`，向市民提供`clothing`服务(需求由`service_clothing`声明)。

## 关键设计

- `GetRequirements()`：`{component_clothing_luxury, {1,1}}`；`GetPower()`=1。每间`room_clothing_luxury`自带一个组件，所以每间店一个组织。
- 经济参数：初始资金10万元、2个股东各占0.5、分红率0.5、日薪150元。`MonthlySettle`同商店：缺钱增发、按利润扩缩高档服装店员(满编的50%~200%)。
- 服务：按库存卖(同超市)：`CollectServices`只上报服务类型是`clothing`的货，单价=零售价、质量=商品自身的`service_quality`、容量=库存；`ApplyServiceUsage`扣`self.stock.<name>`。库存来自房间的`storage_clothing_luxury`(全靠进口)。
- **不出口服务**(`exportServices`保持false)：来买的人少就亏钱。
- 组织脚本`Resource/Story/organization_clothing_luxury.script`(只有空的`game_start`)：有脚本的组织才算卖家。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_clothing_luxury_saler`，消费依赖`component_clothing_luxury`/`room_clothing_luxury`)。
