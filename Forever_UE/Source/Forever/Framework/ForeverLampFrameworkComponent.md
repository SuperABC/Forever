# ForeverLampFrameworkComponent.h / .cpp

## 职责

全图路灯的生成与驱动：`GenerateLamps(map)`把Core(`Map::GetLamps()`)里的每盏灯生成成一个`ALampElement`蓝图Actor，并把灯杆网格收进全城共享的ISM；`UpdateLamps(time, latitude, darkWeather, deltaTime)`按游戏时间、日期和天气计算全城灯亮度，按玩家相机距离切换每盏灯的近/远。灯头、灯具模型、光斑Decal、真实光源参数在灯蓝图及其`ALampElement`基类上。

## 关键设计

- **灯Actor + 全城共享灯杆ISM**：每盏灯仍是一个`ALampElement`蓝图Actor(真实光源、光斑Decal、近/远状态都在Actor上)，但它的静态网格组件不再自己渲染。`RegisterLampMesh`遍历Actor上的所有`UStaticMeshComponent`(跳过ISM)，按“灯蓝图类路径#组件名”查/建`FLampMeshPart`(`meshParts`)，把网格组件的世界变换排进全城共享的`UInstancedStaticMeshComponent`，再隐藏Actor自己的网格组件并关掉其碰撞。ISM的碰撞按这种灯的`FLampMeshSettings::hasCollision`决定。同一个蓝图里有多个静态网格组件时各得一个ISM；不同类型的路灯因蓝图类不同也各得各的ISM。
- **蓝图加载**：`GetOrLoadClass(blueprintPath)`调用`UModAssetSubsystem::LoadClassOf(..., ALampElement::StaticClass())`；加载失败只打一次Warning并跳过该路径的所有灯。`GenerateLamps`先按Core的`Lamps::GetBlueprintPaths()`建索引表，再逐灯`SpawnLamp`：位置`(x*1000, y*1000, Map::SampleHeight(x,y)*1000)`，yaw弧度转度，`AlwaysSpawn`。所以必须在地形网格能采样高度之后调用。
- **生成期间批量添加**：`GenerateLamps`里`RegisterLampMesh(..., batch=true)`只把变换攒进`FLampMeshPart::pending`，生成结束由`CommitLampInstances`对每个ISM一次`AddInstances`并记一条日志。`AddLamp`的`batch=false`立即`AddInstance`。初始灯id沿用Core的`lamp.id`，`nextLampId`取最大值+1。`RemoveLamp`销毁Actor并把对应ISM实例缩成0藏起来，不真删实例(删除会重排其它实例下标)，实例下标不复用。`AddLamp`/`RemoveLamp`目前没有运行时调用方。
- **每种灯的ISM参数来自`ALampElement::meshSettings`**：第一次遇到某蓝图的某个网格组件时读`FLampMeshSettings`：发光材质槽与参数名、亮/灭强度、逐实例剔除距离、是否投影、是否有碰撞。同一蓝图类的所有路灯共用这些设置及一个共享发光MID；它们在`GenerateLamps`里第一次建ISM时按当时`currentBrightness`(初始-1，clamp成0即灭)初始化参数。`ApplyEmissive`只在全城亮度目标变化时写每个共享MID的值`Lerp(emissiveStrengthOff, emissiveStrengthOn, brightness)`，不逐灯改材质。材质必须支持ISM/Nanite，现有默认路灯资产是`/Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp`，灯杆网格`SM_Lamp_Street`、灯头槽`StreetLampGlow`、`M_LampGlow`，远光斑材质`M_LampDecal`，生成/更新脚本见`Tools/Internal/Props/make_lamp_actor.py`。
- **开关灯规则**：`target = darkWeather || Daylight::Compute(gameTime, latitude).IsNight(Daylight::HourOf(gameTime)) ? 1 : 0`。夜里(L0/夜定义见`Core/common/daylight.md`，含日落前/日出后的过渡窗口)和白天但天气足够暗(`darkWeather`，由`UForeverWeatherFrameworkComponent::IsDarkWeather`判定)都亮。`currentBrightness`只在目标变化时更新；`ApplyEmissive(target)`写ISM发光材质，再遍历`lampActors`调`ALampElement::ApplyBrightness(target)`更新真实光源/Decal。`GenerateLamps`后把`currentBrightness=-1`，保证下一帧重新同步。`GetBrightness()`返回`max(currentBrightness,0)`，载具车灯经`AForeverFrameworkActor::GetLampFramework()`读它，和路灯同一时间段。
- **灯杆距离剔除**：建ISM时只有`meshSettings.cullDistance>0`才`SetCullDistances(0,RoundToInt(cullDistance))`。默认0：灯杆网格开Nanite，Nanite不认图元最大绘制距离，设正值对Nanite无效；网格非Nanite时才需要设置。该字段和其它`meshSettings`都在灯蓝图的Class Defaults里，不是组件的全局参数。
- **近/远切换**：每`updateInterval`(默认0.2秒)用`PlayerCameraManager::GetCameraLocation`(第一人称、载具、第三人称都以玩家相机看到的位置为准)遍历`lampActors`，用距离平方比较：远的灯距离<`nearDistance`(默认4000cm=40m)调`SwitchNear()`，近处的灯距离>`farDistance`(默认5000cm=50m)调`SwitchFar()`，两者之间是滞回。状态就是灯Actor自己的`IsNear()`，组件不另存一份。新生成的灯默认远。真实光源和Decal的取舍见`LampElement.md`。
- 组件构造函数关闭Tick(`bCanEverTick=false`)，由`AForeverFrameworkActor::Tick`在地形/天气更新之后调用`UpdateLamps`；`GenerateLamps`由“生成路灯模型”阶段调用。`EndPlay`不逐灯清理，Actor随关卡销毁。

## 依赖关系

- 依赖：`Element/LampElement.h`、`Mod/ModAssetSubsystem`、Core `map/map.h`(`Map::GetLamps`/`SampleHeight`)、`common/daylight.h`、`common/utility.h`(`Time`)、`UMaterialInstanceDynamic`、`UInstancedStaticMeshComponent`、`APlayerCameraManager`/`UGameplayStatics`。
- 被谁依赖：`AForeverFrameworkActor`(生成阶段“生成路灯模型”、Tick里调`UpdateLamps`，车灯通过`GetBrightness()`获取当前亮度)。
