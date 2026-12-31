# wind.h / wind.cpp

## 职责

全局风力，`Player`持有(`Player::GetWind()`)，和天气同域。只管"现在风多大"和"什么时候自动变"，
**表现(树的摆动、雨雪斜着飘、风声)全在UE层**，见`Forever/Framework/ForeverWeatherFrameworkComponent.md`。

风力`GetIntensity()`是0~1的数：0=没风，0.15上下是微风，0.5上下是中等的风，1=狂风。风向不在这里(UE层用树的风向)。

## 和天气的关系

风和天气是两个独立的状态，各走各的倒计时，但风力怎么抽看天气有多恶劣：

- **每次重抽**(`Draw`)：`GetRandomNormal(均值, 标准差)`夹到0~1。均值和标准差按**天气的强度**(`Weather::GetIntensity`，不分`cloudy`/`rain`/`snow`)线性取：
  强度0时均值0.15、标准差0.04(稳定的微风)，强度1时均值0.5、标准差0.2(中等风为主，偶尔很大或很小)。
- **自己的倒计时**：间隔=`GetRandomNormal(半天, 3小时)`的游戏分钟数，下限1个游戏小时——均值和标准差都是天气的一半，变得比天气快一倍。
  到点`Tick`按当时的天气强度重抽一次。
- **天气一变就跟着变**：`Player::TickWeather`/`Player::SetWeather`发现天气的`GetRevision()`变了，马上`Refresh`(按新天气重抽风力，倒计时也重抽)。

初始风力0.15。

## 脚本直接设风力

`change_wind`(`ChangeWindChange`，字段`intensity`是表达式)由`Player::ApplyChange`处理：`Wind::Set`夹到0~1→设置→重置倒计时。
之后风仍会自己变(到点，或者天气变了)。UE的控制台命令`Forever.SetWind`也是调`Wind::Set`。

风变了不发事件。

## 存档

`world.player`段里紧跟在天气后面：风力(F32)+距下次自动变风的剩余游戏毫秒(F64)。读档不重抽。

## 依赖关系

- 依赖：`common/utility.h`(`GetRandomNormal`)、`common/random.h`(随机流用天气那一个域`core.weather`)。
- 被谁依赖：`player/player.{h,cpp}`、`Forever/Framework/ForeverFrameworkActor.cpp`(把`GetWind()`交给天气组件)、
  `Forever/Framework/ForeverWeatherFrameworkComponent.cpp`。
