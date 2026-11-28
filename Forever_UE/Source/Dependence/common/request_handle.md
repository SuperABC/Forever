# request_handle.h / request_handle.cpp

## 职责

`RequestHandle`：定义在Dependence层、供所有mod使用的"向Core发请求"接口。借鉴HTTP：**方法(Get/Post) + 请求类型 + 参数对象 → 状态码 + 响应体**。
`request_handle.cpp`只有一行`#include`（满足"每个头文件配一个编译单元"的约定）。Core的实现是`Core/common/request_implement.h`的`RequestImplement`，
全部请求类型、参数和响应字段见`Core/common/request_implement.md`（唯一的权威清单）。

## 接口

```cpp
RequestStatus Get(const char* type, const JsonValue& params);   // 查：不改任何状态(同HTTP GET)
RequestStatus Post(const char* type, const JsonValue& params);  // 改(同HTTP POST)
const JsonValue& GetResponse() const;                           // 最近一次请求的响应体
RequestStatus Get(const char* type); RequestStatus Post(const char* type); // 不带参数的便捷写法(非虚)
```

- **type是两个小写英文词**，同一个资源的查和改同名(比如Get/Post "global setting"、Get/Post "music track")。CoreTest检查这条规则。
- **params是参数对象**，不再有`"post"`字段。
- **成败看返回的状态码**，响应体里不再有`"result":"success"`。成功时响应体是数据；失败时一律是`{"error": "原因"}`。

## 状态码`RequestStatus`(数值同HTTP)

| 状态 | 值 | 什么时候 |
|---|---|---|
| `Ok` | 200 | 成功 |
| `BadRequest` | 400 | 参数缺失/类型不对、值不合法(比如time_flow_ratio<=0、回复不是发给自己的短信) |
| `NotFound` | 404 | 没有这种请求类型，或要找的东西不存在(没有这个市民、这条音轨、这个设置) |
| `MethodNotAllowed` | 405 | 这种类型只能Get却用了Post，或者反过来 |
| `Conflict` | 409 | 当前状态不允许(短信已经回复过) |
| `Unavailable` | 503 | 需要的域还没建好、没有操控的市民、截屏回调没注入 |

## 写法

```cpp
JsonValue params(DATA_OBJECT);
params["track"] = "phone_music";
if (request->Get("music track", params) != RequestStatus::Ok) return;   // 失败原因在GetResponse()["error"]
const JsonValue& track = request->GetResponse();
```

## 关键设计

- **`GetResponse()`返回引用而不是按值返回**：避免跨模块传值触发"由哪个模块的分配器释放"的问题。响应体的生命周期留在实现方(Core)，
  mod侧只读引用，下一次请求之前有效，不持有、不释放(CONVENTIONS.md §4)。
- **type用`const char*`传**，不跨DLL传`std::string`。
- 析构和三个虚方法都是`virtual`(跨DLL暴露的类的约定)。两个不带参数的便捷重载是非虚的内联函数，在调用方那一侧构造空参数对象；
  实现类(`RequestImplement`、ModHost的`StubRequest`、测试里的桩)要写`using RequestHandle::Get; using RequestHandle::Post;`，
  否则覆盖版本会把它们遮住。

## 依赖关系

- 依赖：`common/json.h`(`JsonValue`)。
- 被谁依赖：所有带`RequestHandle*`参数的mod接口(AppMod/PuzzleMod的Init/Loop/Back/Refresh/Exit、WeaponMod::OnFire、
  PartyMod::ChooseMeetingRoom、SchedulerMod/JobMod/OrganizationMod的DailyPlan/ExecNode/CollectServices、ScriptMod::WrapScript)、
  `player/canvas.h`的`LoadModImage`；实现方见`Core/common/request_implement.md`、`Tools/ModHost/README.md`。
