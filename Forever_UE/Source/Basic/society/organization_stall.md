# organization_stall.h / organization_stall.cpp

## 职责

`StallOrganization`(`organization_stall`)：路边摊组织(2026-12-09)，一个组织认领一个`component_stall`(即一个摊位)。

## 关键设计

- `GetRequirements()`：`{component_stall, {1,1}}`；`GetPower()`=1。路边摊楼每个摊位按`stall` tag抽房间、各用自带的`component_stall`，所以每个摊位一个组织。
- 岗位：`DesignJobsForRoom`对按`stall` tag分到的房间或`room_stall`按容纳量配`job_stall_keeper`(摊主)；`room_stall`容纳量1，每个摊位一个摊主。`MonthlySettle`只算增发(`DistressIssue`)，**不扩招不裁员**，摊主固定1个(用户定)。
- 经济参数(小本经营，用户定)：初始资金2万元、1个股东占100%、日薪120元(2026-12-12从100元调高)、分红比例0.5；不指定`scriptModName`，milestone是`organization_stall`(`Resource/Story/organization_stall.script`，空的game_start)，有Script才会被`Economy::RunServices`当作卖家。
- 服务：照餐厅，只卖`food`(汉堡)，库存来自房间`storage_stall`(容量10，物流从汉堡厂补)；**单价=零售价的1.2倍**(比餐厅的2倍便宜、比超市的零售价贵)，**质量=商品自身的`service_quality`+0.1**(2026-12-11，原来直接用商品质量；汉堡0.1，摊位卖出是0.2)。`ApplyServiceUsage`扣`self.stock.<name>`。玩家在摊主那里点「购买汉堡」(`open_shop`)买。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`(`DistressIssue`)、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_stall_keeper`，消费依赖`component_stall`/`room_stall`)；`Core/society/organization.h`消费。
