# organization_storage.h / organization_storage.cpp

## 职责

`StorageOrganization`(`organization_storage`)：仓储公司(2026-12-08)，经营固体仓库建筑(要求1个`component_storage`)。

## 关键设计

- 开局资金20万元、10个股东各10%、分红比例0.5、日薪100元，同其它组织。
- 定员：每间`room_storage_solid`固定1个`job_warehouse_keeper`(不按房间容纳量、不随利润扩缩)。
- **目前只花钱没有收入**(用户2026-12-08定)：支出是工资和库房房租；货物进出库时Society按批发价自动付款/收款，同价买进卖出不赚钱。亏损时照通用规则`DistressIssue`增发股票补钱。仓储收入(仓储费之类)见TODO.md。
- Script只有`milestoneNames={"organization_trucks"}`(2026-12-13)：开局`grant_vehicle`分配3~6辆truck，停在固体仓库的货车车位。有了Script会被Economy当成卖家，但不提供任何服务，不卖东西。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_warehouse_keeper`；消费依赖`component_storage`、`room_storage_solid`)。
