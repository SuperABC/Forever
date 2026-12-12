# organization_market.h / organization_market.cpp

## 职责

`MarketOrganization`(`organization_market`)：超市(2026-12-11从`organization_shop`独立出来)。认领1个`component_market`(一座超市一个)，在超市大厅`room_market`配`job_market_saler`、后排仓库`room_warehouse`配`job_warehouse_keeper`，按库存卖货(现在是汉堡)。

## 关键设计

- 参数、月结、服务都照原来`organization_shop`管超市的那部分：初始资金20万元、10个股东各占0.1、分红率0.5、日薪100元；收银员按利润扩缩(满编的50%~200%)，仓库管理员平时满编、吃紧时缩到一半。
- 服务：`CollectServices`遍历`self.stock.<type>`库存>0、服务类型不为空的货，按零售价、商品质量、容量=库存上报；`ApplyServiceUsage`扣`self.stock.<name>`。库存在`room_warehouse`的`storage_shop`里(每天补满，城里不够就进口)。
- 组织脚本`Resource/Story/organization_market.script`(只有空的`game_start`)。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_market_saler`/`job_warehouse_keeper`，消费依赖`component_market`/`room_market`/`room_warehouse`)。
