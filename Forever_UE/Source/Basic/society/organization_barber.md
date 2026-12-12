# organization_barber.h / organization_barber.cpp

## 职责

`BarberOrganization`(`organization_barber`)：理发店(2026-12-11)，认领1个`component_barber`，在`room_barber`里配`job_barber`，向市民提供`haircut`服务(需求由`service_haircut`声明)。

## 关键设计

- `GetRequirements()`：`{component_barber, {1,1}}`；`GetPower()`=1。每间`room_barber`自带一个组件，所以每间店一个组织。
- 经济参数：初始资金10万元、2个股东各占0.5、分红率0.5、日薪150元(2026-12-12从100元调高)。`MonthlySettle`同商店：缺钱增发、按利润扩缩理发师(满编的50%~200%)。
- 服务：按人卖(同视频公司)：`CollectServices`上报一条`haircut`服务，单价50元、质量0.3、容量=`self.employees`×8份/人/天(满产时每人每天营业额400元)。没人在岗就不提供。
- **不出口服务**(`exportServices`保持false)：来买的人少就亏钱。
- 组织脚本`Resource/Story/organization_barber.script`(只有空的`game_start`)：有脚本的组织才算卖家。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_barber`，消费依赖`component_barber`/`room_barber`)。
