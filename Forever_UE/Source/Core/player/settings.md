# settings.h / settings.cpp

## 职责
全局设置字典`GlobalSettings`：任意"键 → 值"，值是`ValueType`(int/double/bool/string，保留类型)。由`Player`持有(`Player::GetSettings()`)，随`world.player`段存档。给需要全局可调、脚本或mod能改的参数用(时钟流速、以后的音量/难度之类)，新增一个可调项不用再单独接一遍读写和存档。

## 读写入口
| 方向 | 入口 | 说明 |
|---|---|---|
| 写(开局) | 主线脚本顶层`global_settings` | 任意键，值是JSON标量(布尔/整数/小数/字符串)，对象/数组/null警告跳过；多个主线脚本按顺序后者覆盖前者；只在新开局写(`AForeverFrameworkActor::EnsurePlayerGenerated`)，读档用存档里的 |
| 写(运行时) | `global_setting` Change(setting, value) | `setting`是字面量键名，`value`是表达式，求值结果原样存(保留类型)；`Player::ApplyChange`执行 |
| 写(mod/app) | 请求`Post "global setting" {key, value}` | `value`是JSON标量，不合法400 |
| 读(代码) | `GetDouble/GetInt/GetBool/GetString(key, fallback)`、`Find(key)` | 没有这个键返回fallback/nullptr |
| 读(脚本) | `$$system.setting.<键>` | UE层`UForeverStoryFrameworkComponent::UpdateSystemTime`在字典的变更计数变了时整份写进系统变量；脚本不能直接写`system.`，改要用`global_setting`，下一帧才同步过去 |
| 读(mod/app) | 请求`Get "global setting" {key}` | 返回`value`(保留类型)，没有这个键404 |

## Core认的键
`settings.cpp`的`kKnownKeys`表登记Core自己用到的键：默认值 + 校验(把合法值规范化，不合法返回原因，`Set`失败不改任何东西)。目前有：
- `latitude`(`GlobalSettings::kLatitude`，2026-12-17)：纬度(度)，北极90到南极-90，默认30(北纬30度)，超出范围或不是数字不接受，整数也存成double。
  `Weather`自动换天气时也读它：热带永不下雪、寒带永远下雪、温带按正午太阳高度随纬度长短不同；UE的`UForeverSkyFrameworkComponent`每帧读它算太阳、月亮、星空的真实轨迹(日出日落随纬度和季节变，极昼极夜用连续太阳高度过渡)，见`Forever/Framework/ForeverSkyFrameworkComponent.md`。
- `time_flow_ratio`(`GlobalSettings::kTimeFlowRatio`)：游戏时钟流速，1.0=1真实秒1游戏分钟，默认1.0，必须是正数，整数也统一存成double。`Player::Tick`每帧读它，UE层的交通/市民移动也用它把真实秒换算成游戏秒(都是`GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0)`)。调高后单帧跨过的游戏时间会变长，线路车排队可能因单步超过30游戏秒而整帧失效并出现重叠，见`Core/traffic/route.md`"排队"。

其余键不校验、原样存，由用到它的mod或脚本自己解释。新增一个Core用到的设置就在`kKnownKeys`里加一行。

## 其它规则
- `Set`值没变不算变更；`ChangeCount()`只在真的改了值时加1，不存档。
- 键不能为空串。没有删除操作(用不到的键留着无害)。

## 存档
`world.player`段尾(短信库之后)：`U32 条数`，每条`Str 键, U8 类型(0 int/1 double/2 bool/3 string), 值`，按键排序。读档时逐条走`Set`(Core认的键照样校验，不合法的丢掉保留默认值)。time_flow_ratio只存在这里，段头不再单独存一份。不升版本。

## 依赖关系
- 依赖：`common/utility.h`(`ValueType`)、`common/json.h`(`FromJson`)。
- 被谁依赖：`Player`、`player.cpp`、`common/implement.cpp`、`story/script.cpp`(`global_settings`解析)、UE的`AForeverFrameworkActor`(开局应用)和`UForeverStoryFrameworkComponent`(同步system变量)。
