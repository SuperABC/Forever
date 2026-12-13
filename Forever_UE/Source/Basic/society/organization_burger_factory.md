# organization_burger_factory.h / organization_burger_factory.cpp

## 职责

`BurgerFactoryOrganization`(`organization_burger_factory`)：汉堡厂公司(2026-12-08，由原来三种工坊共用的`organization_manufacture`拆出来)，要求1个`component_burger_factory`。

## 关键设计

- 经济参数同原工厂组织：初始资金20万元、10个股东各0.1、分红比例0.5、日薪120元(2026-12-12从100元调高)。
- **岗位**：`room_burger_factory`按容纳量满编配`job_burger_worker`；月结按利润扩缩工人(每个房间满编的50%~200%)，缺钱增发，辅助函数在`organization_common.*`。
- **开局货车**：`milestoneNames`里还有`"organization_trucks"`(2026-12-13)，开局`grant_vehicle`分配3~6辆truck，停在B1车库。
- **送货脚本**：`milestoneNames={"organization_burger_factory", "organization_trucks"}`，`Resource/Story/organization_burger_factory.script`(原`organization_manufacture.script`的拷贝)：每天10:00按`self.delivery`列表派员工开卡车送货、送完开回来、回不去走路回。纯视觉。
- `GetName()`全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_burger_worker`；消费依赖`component_burger_factory`、`room_burger_factory`)。
