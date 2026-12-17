# ForeverSkyFrameworkComponent.h / .cpp

## 职责

昼夜循环：根据`Player::GetTime()`驱动场景里的太阳/月光(同一盏`DirectionalLight`)、环境光(第二盏`DirectionalLight`)、`SkyAtmosphere`、
`SkyLight`、`ExponentialHeightFog`、`PostProcessVolume`，以及画星空和月亮的天穹。不对应`ForeverFrameworkComponent.md`域对照表里的任何一个Framework Actor。

## 关键设计

1. **全部C++驱动，不开自己的Tick**：`AForeverFrameworkActor::Tick()`每帧调`UpdateSky(const Time&)`(见`ForeverFrameworkActor.md`"Tick"一节的规矩)。
2. **程序化生成，不依赖手动摆放**：`EnsureSkyGenerated()`幂等，各个Actor先找关卡里现成的，找不到再`SpawnActor`(环境光、天穹总是新Spawn)。
3. **每帧瞬时重算直接赋值，没有插值**——视觉平滑纯粹来自`chronode`连续变化(天气缩放的平滑在Weather组件里做)。
4. **没有`UCurveFloat`**，全部是硬编码的三角函数和关键帧。日月星的位置只由游戏日期+时刻算出，**不进存档**。

## 昼夜数学

- `chronode`(当天进度，`[0,1)`)：`(h*3600+m*60+s+ms/1000)/86400`，在`UpdateSky`里算。
- 太阳：俯仰角`Lerp(90°, -270°, chronode)`；强度=`SunIntensityFactor×100000×weatherLightScale`，`SunIntensityFactor=relu(-cos(2π·chronode))`
  (太阳仰角的正弦，6~18点亮、地平线以下恰好为0，光不会从地下照上来)。颜色按8个关键帧分段HSV插值，0.3~0.7正午平台，首尾同为夜间色。
- 大气：`MultiScatteringFactor=Clamp(sunIntensity/50000, 0.1, 1)`，`sunIntensity`含天气缩放。
- 雾：密度=`(0.08 - (1-|chronode-0.5|*2)^2 * 0.03) * kFogDensityScale(0.5) * weatherFogScale`，午夜最浓0.04、正午最淡0.025。`bEnableVolumetricFog`在生成时一次性打开。普通雾和体积雾的起始距离都设为10000cm（100米）：近处清晰；想调整就改`kFogStartDistance`/`kFogDensityScale`。
- **白天系数t**(`DayFactor`)：太阳高度正弦在0.03~0.35之间smoothstep，0=深夜、1=白天。区间必须在日出之后，否则破晓前曝光/环境光就先亮、太阳还没出现天就亮了。

## 夜晚变暗(全部按t插值，`Category="Sky|Night"`，PIE里调)

- **环境光**`ambientLight`：不投影的`DirectionalLight`，光会穿透所有几何体，解决没有窗户的封闭室内(地下室)一片漆黑——`sunLight`/`skyLight`的贡献都按"能看到多少天空"算，封闭空间天然是0，
  所以不能用SkyLight代替。强度=`Lerp(nightAmbientLux=2, dayAmbientLux=300, t)×Lerp(1, weatherLightScale, 0.5)`(天气只压一半，阴天室内不至于太暗)。
  `SetAtmosphereSunLight(false)`，不参与"谁是大气/云层的太阳"。
- **曝光**(`UpdatePostProcess`，单位EV100，越大越暗)：`AutoExposureMinBrightness=Lerp(nightExposureEV=3, dayExposureMinEV=-10, t)`，`Max=dayExposureMaxEV=20`不分昼夜
  (夜里不设上限，室内开灯等亮处才能自动压暗，否则被高灵敏度曝光爆掉)；`LocalExposureShadowContrastScale`夜1.0、昼0.8。
  `nightAmbientLux`和`nightExposureEV`要配合调：环境光越亮，EV要越大才压得住；夜里太亮先加大`nightExposureEV`(每+1暗一档)。
- **SkyLight**：Movable+`SetRealTimeCaptureEnabled(true)`，跟着SkyAtmosphere变暗，不手动改强度。
- `GetCurrentExposureEV()`/`GetReferenceDayEV()`(15)：识别名牌这类固定亮度的世界UI、红绿灯灯罩发光按它换算亮度(`ForeverIdentifyComponent`、`UForeverTrafficLightFrameworkComponent`)。室内夜里实际曝光在Min~Max之间浮动，名牌会偏暗一些。
- `PostProcessVolume`：对找到/生成的体积总是设`bUnbound`、`Priority=100`、三个曝光`bOverride_*`和Lumen刷新速度(`lumenSceneLightingUpdateSpeed`/`lumenFinalGatherUpdateSpeed`，默认3)。
  override不开则赋值无效。夜里仍太亮时先查关卡里是否手放了别的后处理体积或相机后处理覆盖。

## 夜空(月亮、月相、星空，2026-12-17)

- **位置**(`UpdateSky`开头算好，几个`Update*`共用)：
  - 太阳：这个游戏里太阳每天绕Y轴转一圈(-X升起、正午过天顶、+X落下)，`sunDirection`=从地面指向太阳。
  - 月相`moonPhase`(0新月、0.5满月)：从2000-01-06 18:14的新月起按朔望月29.53天循环，日期用`FDateTime`换成天数。
  - 月亮：在同一个转动里落后太阳`月相×一圈`(满月正好在太阳对面，上弦月傍晚在头顶)，轨道再绕X轴倾斜5度，新月时不会正好挡住太阳。
  - 星空：和太阳同一个转轴同方向，每天一圈、每年多一圈(恒星日比太阳日短)，`starAngle`。
- **月光=sunLight那盏灯**：太阳高度正弦≤0时转向月亮，强度`moonLux×sqrt(月相亮面比例)×月亮高度正弦×nightWeight×天气光照系数`，颜色`moonLightColor`。
  `moonLux`默认12 lux，比真实月光亮得多：夜里有2 lux环境光和曝光下限`nightExposureEV`，真实的0.3 lux叠上去完全看不出来(2026-12-17用户反馈"完全没感受到月光")；
  亮面比例开平方是为了娥眉月、上下弦月也有明显月光。新游戏开局2308-01-01是亮面约38%的娥眉月，傍晚在西边、半夜前落下。
  `nightWeight`在太阳落到地平线下一点(高度正弦0~-0.1)里从0渐到1，切换那一刻两边强度都是0，阴影方向不跳；日出前反过来。
  不另加投影方向光，阴影开销不翻倍；大气、体积云、SkyLight都跟着这盏灯，月夜的天空和云是暗蓝色。新月那几天没有月光，只剩环境光。
  `currentSunLux`夜里是月光照度(水下后处理、大气多次散射都按它)。
- **天穹**：`/Engine/EngineSky/SM_SkySphere`放大到半径50km放在原点(包住整张地图和云层)，材质`/Game/Asset/Sky/Material/M_NightSky`的动态实例，
  不投影、不碰撞、不进Lumen场景/光线追踪。资产缺失只警告一次，天空照旧由SkyAtmosphere直接画(没有星星月亮)。
  - 材质是"作为天空"(Is Sky)的不受光材质：天穹挡住了原来大气直接画天空的地方，所以材质里自己画大气(`SkyAtmosphereViewLuminance`)
    和0号大气光的圆盘(`SunDiskScale`，夜里0号光是月光，圆盘关掉)，再加星星和月亮(自定义节点)。生成工具见`Tools/Internal/NightSky`。
  - 星星：立方体星图(含银河)按`StarRotation`转回去取样，乘`starBrightness×(1-白天系数)`，贴近地平线变暗。体积云画在天穹前面，阴雨天被云挡住。
  - 月亮：圆盘视直径`moonAngularDiameter`(默认1.5度，比真实大)，月面贴图给反照率，球面法线对太阳方向算明暗=月相；亮度`nightMoonBrightness`/
    `dayMoonBrightness`按白天系数插值(白天天空亮，要大得多才看得见)。
  - 高度雾本来就作用在天空像素上，换成天穹后效果一样。
- **要在PIE里调的**：`starBrightness`(和`nightExposureEV`配合)、`moonLux`、`moonAngularDiameter`、`nightMoonBrightness`/`dayMoonBrightness`，都在`Sky|Night`分类。

## 天气缩放

`SetWeatherScales(lightScale, fogScale)`由`UForeverWeatherFrameworkComponent`每帧写入(已平滑)：太阳强度和大气散射因子乘`lightScale`，环境光只吃一半，雾浓度乘`fogScale`。晴天都是1。见`ForeverWeatherFrameworkComponent.md`。

## 引擎坑

- **代码`SpawnActor`出来的灯光`Mobility`默认Static**(编辑器拖进关卡的才是Movable)。Static灯光运行时改旋转不会重新渲染，现象是"数值/日志全对但太阳纹丝不动"；
  未烘焙的运行时几何体上Static灯光也可能不生效。所以两盏方向光、SkyLight都显式`SetMobility(Movable)`。
- **两个方向光抢forward shading**：`ForwardShadingPriority`默认都是0会报`MultipleDirLightsConflictForForwardShading`，体积雾/半透明/水面会按亮度二选一。
  `sunLight`显式设成1(数值高的赢)，`ambientLight`保持0。
- `ADirectionalLight::GetLightComponent()`返回基类，要`Cast<UDirectionalLightComponent>`；`ASkyAtmosphere`有`GetComponent()`，`AExponentialHeightFog`没有，要`GetComponentByClass<UExponentialHeightFogComponent>()`。

## 依赖关系

- 依赖：`common/utility.h`(`Time`，只读不持有)。
- 被谁依赖：`AForeverFrameworkActor`(`skyFramework`，`Tick()`里`UpdateSky(*player->GetTime())`)；`UForeverWeatherFrameworkComponent`(`SetWeatherScales`)；`ForeverIdentifyComponent`、`UForeverTrafficLightFrameworkComponent`(曝光EV)。
