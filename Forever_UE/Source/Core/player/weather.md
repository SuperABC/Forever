# weather.h / weather.cpp

## 职责

全局天气状态，`Player`持有(`Player::GetWeather()`)，和游戏时钟同域。只管"现在是什么天气、多大"和"什么时候自动换"，
**表现(云/光照/雨雪)全在UE层**，见`Forever/Framework/ForeverWeatherFrameworkComponent.md`。风是另一个独立的状态，见`wind.md`。

## 天气=类型+强度

类型只有三种：`cloudy`/`rain`/`snow`(`Weather::ToName`/`FromName`在字符串和枚举之间转换，脚本里的`change_weather`/`weather_change`都用这些字符串)。
强度`GetIntensity()`是0~1的数：

| 类型 | 强度的含义 |
|---|---|
| `cloudy` | 云量：0=晴空，0.5=云刚好铺满整个天空，0.5到1云更厚、天更暗 |
| `rain` | 雨的大小，地面有多湿、积多少水也跟着它；同时自带`0.5+0.5×强度`的云量 |
| `snow` | 雪的大小(雪花多密)；地面积雪只看下了多久，雪小积得慢、雪大积得快；云量同`rain` |

`GetCloudiness()`把这条规则算好：`cloudy`就是强度，`rain`/`snow`是`0.5+0.5×强度`。没有单独的"晴天"，晴天就是强度0的`cloudy`。

## 自动换天气

- `Player::TickWeather`按`deltaMs`(游戏毫秒)推进`Weather::Tick(deltaMs, month)`：倒计时到0就随机换一次并重抽间隔。
- **间隔**=`GetRandomNormal(1天, 6小时)`的游戏分钟数，下限2个游戏小时(防止负数/过密)。一次Tick最多换一次。
  默认流速(`time_flow_ratio=1`)下现实1440秒(24分钟)是游戏里一天(算上睡觉更短)，所以睡一觉起来天气常常就变了。
- **随机选择**(`PickRandom`)：八成是`cloudy`，两成是雨雪——冬季(12~2月)是`snow`，其它月份是`rain`，冬天不下雨、其它季节不下雪。
  **脚本强制换天气不受季节限制**。
  - `cloudy`的强度=均匀随机数的2.7次方：大约一半时候不到0.15(晴)，八成时候不到0.5(云没铺满)，剩下两成是阴天。
  - 雨雪的强度=`0.1+0.9×均匀随机数的1.5次方`：小的多、大的少，约六成不到0.5。
- 初始是强度0的`cloudy`(晴天)，倒计时是新抽的一个间隔。

## 脚本强制换天气

`change_weather`(`ChangeWeatherChange`，字段`weather`和`intensity`都是表达式，`intensity`不写按0.5)由`Player::ApplyChange`处理(Core就认得，不用UE层拦截)：
`Player::SetWeather`→`Weather::Set`校验名字(非法打警告忽略)→强度夹到0~1→设置→**重置倒计时**(重新抽一个间隔)。
和当前完全相同(类型一样、强度一样)不标记变化，但倒计时照样重置。UE的控制台命令`Forever.SetWeather`走同一个`Player::SetWeather`。

## 变化通知

- `Weather::ConsumeChanged()`取走"变了"标记(类型或强度变了都算)。`AForeverFrameworkActor::Tick`每帧调用，变了就
  `UForeverStoryFrameworkComponent::BroadcastWeatherChange`广播`weather_change`事件(自动换和脚本换走同一条路，带变化后的类型和强度)，
  再把当前天气交给`UForeverWeatherFrameworkComponent::UpdateWeather`。**读档不广播**(读档恢复不走ConsumeChanged的"变了")。
- `GetRevision()`每变一次加一，是给`Player`用的：天气一变，风马上按新天气重抽一次(`wind.md`)。它和`ConsumeChanged`的标记互不影响。

## 存档

`world.player`段里：天气类型(U8)+强度(F32)+距下次自动换天气的剩余游戏毫秒(F64)，后面紧跟风的两个数(`wind.md`)。
更早的存档没有这一块，读到末尾就当没有(晴天+新抽的倒计时)。**没有升段版本号、没写迁移**。

## 依赖关系

- 依赖：`common/utility.h`(`GetRandom`/`GetRandomNormal`/`debugf`)。
- 被谁依赖：`player/player.{h,cpp}`、`Forever/Framework/ForeverFrameworkActor.cpp`、
  `Forever/Framework/ForeverWeatherFrameworkComponent.cpp`。
