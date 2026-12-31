# organization_storage.h / organization_storage.cpp

## 职责

`StorageOrganization`(`organization_storage`)：仓储公司(2026-12-08)，经营固体仓库建筑(要求1个`component_storage`)。

## 关键设计

- 开局资金30万元、15个股东均分(每人2万元；2026-12-15从20万/10个调高：要先垫钱囤货)、分红比例0.5、日薪100元，同其它组织。
- 定员：每间`room_storage_solid`固定1个`job_warehouse_keeper`(不按房间容纳量、不随利润扩缩)。
- **收入是进出库差价**(2026-12-15)：工厂卖剩的货按出口价买进，工厂不够时按批发价卖出，由`Settlement::SettleGoods`自动结算；支出是工资和库房房租。只有供给忽多忽少时才有货进出，所以工坊产能和市民需求每天都有波动(`ManufactureMod::outputFluctuation`、`ServiceMod::cityFluctuation`)。供给长期多于需求时仓库大部分时间是满的、收入少。亏损时照通用规则`DistressIssue`增发股票补钱。
- Script只有`milestoneNames={"organization_trucks"}`(2026-12-13)：开局`grant_vehicle`分配3~6辆truck，停在固体仓库的货车车位。有了Script会被Economy当成卖家，但不提供任何服务，不卖东西。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_warehouse_keeper`；消费依赖`component_storage`、`room_storage_solid`)。
