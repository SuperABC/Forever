# organization_farm.h / organization_farm.cpp

## 职责

`FarmOrganization`(`organization_farm`)：农场公司，要求1个`component_farm`。

## 关键设计

- 经济参数同其他组织：初始资金20万元、10个股东各0.1、分红比例0.5、日薪100元。
- **岗位**：`room_farm`按容纳量满编配`job_farm_worker`；月结用`HeadcountDelta`按利润扩缩工人(每个房间满编的50%~200%)，缺钱时`DistressIssue`增发，辅助函数在`organization_common.*`。
- **送货脚本**：`milestoneNames={"organization_farm"}`，`Resource/Story/organization_farm.script`。每天10:00按`self.delivery`列表给每个目的地派一个员工做`delivery`任务，只给`truck`一种交通方式：卡车要停在员工当前所在建筑的停车位里、目的建筑要有能停卡车的空位。返程`return`同样是`truck`，返程失败(`task_failed`)时改派空串(`return_walk`)走路回去。**Basic没有给农场配车**，城里没有卡车(其它mod/玩家停的车)时送货任务派不出去或失败；这只是送货的演出，不参与货物/库存结算。
- `GetName()`全局唯一：static计数器+id+现拼。

## 依赖关系

- 依赖：`society/organization_mod.h`、`organization_common.h`、`common/json.h`。
- 被谁依赖：`basic.cpp`注册(存在依赖`job_farm_worker`；消费依赖`component_farm`、`room_farm`)。
