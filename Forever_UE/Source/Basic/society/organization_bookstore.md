# organization_bookstore.h / organization_bookstore.cpp

## 职责

`BookstoreOrganization`(`organization_bookstore`)：书店(2026-12-11)，认领1个`component_bookstore`，在`room_bookstore`里配`job_bookseller`，向市民提供`book`服务(需求由`service_book`声明)。

## 关键设计

- `GetRequirements()`：`{component_bookstore, {1,1}}`；`GetPower()`=1。每间`room_bookstore`自带一个组件，所以每间店一个组织。
- 经济参数：初始资金10万元、2个股东各占0.5、分红率0.5、日薪100元(同店员)。`MonthlySettle`同商店：缺钱增发、按利润扩缩书店店员(满编的50%~200%)。
- 服务：按库存卖(同超市)：`CollectServices`只上报服务类型是`book`的货，单价=零售价、质量=商品自身的`service_quality`、容量=库存；`ApplyServiceUsage`扣`self.stock.<name>`。库存来自房间的`storage_bookstore`(全靠进口)。
- **不出口服务**(`exportServices`保持false)：来买的人少就亏钱。
- 组织脚本`Resource/Story/organization_bookstore.script`(只有空的`game_start`)：有脚本的组织才算卖家。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_bookseller`，消费依赖`component_bookstore`/`room_bookstore`)。
