# service_factory.h / service_factory.cpp

## 职责

`ServiceFactory`是`ServiceMod`(市民需求)的注册表/工厂：创建、销毁、枚举已启用的service，转发注册时的大类和权重。

## 关键设计

- 和`PartyFactory`同一套最小注册表模式(全部公开方法`virtual`、`creator`/`deleter`裸函数指针、`DestroyService`走注册时的deleter、`SetModArgs`/`GetLiveInstances`/`UnregisterExcept`)，理由见`map/zone_factory.md`。
- **每个启用的id各创建一个实例**(`Society::Init`遍历`GetRegisteredIds()`)。`GetRegisteredIds()`返回**按字典序排序**的id：Core按这个顺序建实例、决定同一大类的显示名、按权重分配市民，必须稳定。
- `CreateService`之后工厂立刻调一次`SetProperty()`，再由`RandomRegistry::BindInstance`绑定每实例随机流；`DestroyService`解绑。
- `RegisterService(id, creator, deleter, category, power)`：
  - `category`是子类的`static const char* GetCategory()`，注册时在宿主侧拷成string(同`VehicleFactory::CategoryFunc`，避免跨DLL传`std::string`)；空着打警告(这个service不会生成任何需求)。`GetCategory(id)`未启用返回空串。
  - `power`是子类的`static float GetPower()`(同`OrganizationFactory::PowerFunc`)；`GetPower(id)`在mod自己的随机流里转发调用，未启用返回0。返回原值，Core用`ClampModWeight`夹到[0,1]，ModTest查原值。
- 配置键：`config.json`的`"service_mods"`(概念key`Services`)；id可以是任意字符串，习惯上写成`service_<name>`。

## 依赖关系

- 依赖：`society/service_mod.h`、`common/random.h`、`common/error.h`、`common/utility.h`。
- 被谁依赖：`Core/common/registry.h`持有唯一实例，`Core/society/society.h`。
