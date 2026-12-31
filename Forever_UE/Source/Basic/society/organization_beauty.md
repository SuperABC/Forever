# organization_beauty.h / organization_beauty.cpp

## 职责

`BeautyOrganization`(`organization_beauty`)：美容院(2026-12-11)，认领1个`component_beauty`，在`room_beauty`里配`job_beautician`，向市民提供`beauty`服务(需求由`service_beauty`声明)。

## 关键设计

- `GetRequirements()`：`{component_beauty, {1,1}}`；`GetPower()`=1。每间`room_beauty`自带一个组件，所以每间店一个组织。
- 经济参数：初始资金10万元、2个股东各占0.5、分红率0.5、日薪150元(2026-12-12从100元调高)。`MonthlySettle`同商店：缺钱增发、按利润扩缩美容师(满编的50%~200%)。
- 服务：按人卖(同视频公司)：`CollectServices`上报一条`beauty`服务，单价150元、质量0.3、容量=`self.employees`×3份/人/天(满产时每人每天营业额450元)。没人在岗就不提供。
- **不出口服务**(`exportServices`保持false)：来买的人少就亏钱。
- 组织脚本`Resource/Story/organization_beauty.script`(只有空的`game_start`)：有脚本的组织才算卖家。
- `GetName()`必须全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_beautician`，消费依赖`component_beauty`/`room_beauty`)。
