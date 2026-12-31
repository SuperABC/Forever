# ForeverExplosionEffect

## 职责

命中点的一次性程序化爆炸特效(纯视觉，不产生伤害/冲击力)。由脚本的`spawn_effect` Change(`UForeverAssetFrameworkComponent::ApplySpawnEffect`，枪的`weapon_fire`/手雷的`time_up`等事件里)通过`AForeverExplosionEffect::Spawn(world, 位置, 法线, 缩放, 蓝图路径)`生成，本类实例播放`totalDuration`秒后自动`Destroy()`。

## 关键设计

- **几何用引擎内置资产**：网格是`/Engine/BasicShapes/Sphere`球体(直径100cm，按目标半径缩放)+`UPointLightComponent`，由Actor的`Tick`驱动，不使用Niagara。
- **五个层次**：火球(快速膨胀后缓慢胀大并淡出，橙黄→暗红)、冲击波环(压扁的球当圆盘，盘面法线对准命中面，外扩同时淡出)、火花(`SparkCount`=12个小球，命中面法线半球内随机射出，Tick里手动积分重力，不开物理)、闪光(点光源强度平方衰减)、烟(`SmokeCount`=10个小灰球延迟出现、上升变大、淡入淡出)。
- **两个Substrate材质**：`/Game/Asset/Core/Effects/Explosion/ExplosionFire`(Additive，自发光=Color×EmissiveStrength×Opacity×(1-Fresnel)，火球/环/火花共用)和`ExplosionSmoke`(TranslucentGreyTransmittance，自发光=Color，不透明度重载=Opacity×(1-Fresnel)，烟用)。参数名`Color`/`EmissiveStrength`/`Opacity`必须与材质一致。淡出统一动画`Opacity`，火球初期`EmissiveStrength`很高以触发Bloom。路径是`EXPLOSION_FIRE_MATERIAL_PATH`/`EXPLOSION_SMOKE_MATERIAL_PATH`两个宏。
- **曝光在材质里抵消**：项目的太阳和自动曝光由渲染线程处理，C++读不到当前曝光值。所以`ExplosionFire`/`ExplosionSmoke`的自发光都乘了材质节点Eye Adaptation Inverse(1/当前曝光)，让参数值直接等于画面显示亮度，昼夜通用。代码里`emissiveScale`(火)和`smokeBrightness`(烟)只是这个显示亮度的倍率。**不要从这两个材质里去掉该节点**，否则白天特效会变黑。
- **所有部件`NoCollision`+不投阴影**，避免挡后续射线或投出实心阴影。
- **`Spawn`接受任意Actor类**：`effectClassPath`留空=默认用本类；非空时用`UModAssetSubsystem::LoadClassOf(world, path, AActor::StaticClass(), "特效")`取类(路径写法和`.`的补全见该子系统的`Resolve`)。加载/类型校验失败时不生成任何特效(不回退默认爆炸)，子系统打一条Warning并返回`nullptr`。取到的类是本类的子类时走下面的流程；不是(mod自己做的特效Actor)就直接`SpawnActor`，位置=命中点、+Z朝法线、整体缩放=`scale`，不加镜头震动，返回生成的Actor；之后怎么播、何时销毁由那个Actor自己管。`Spawn`返回`AActor*`，`ApplySpawnEffect`拿它去登记所属脚本。
- **延迟生成**：本类用它时`SpawnActorDeferred`先写入法线/缩放再`FinishSpawning`，`BeginPlay`里的初始化(火花方向、环朝向、光源位置)才能用到。
- **镜头震动**：本类`Spawn`末尾用`UGameplayStatics::PlayWorldCameraShake`播放`UForeverExplosionShake`(`ForeverExplosionShake.h/.cpp`)，内半径300cm×`effectScale`满强度、外半径1500cm×`effectScale`衰减为0，所以只有玩家离爆炸近才抖。UE5.7没有`ULegacyCameraShake`，Perlin/Wave模式在未启用的EngineCameras插件里，因此自己继承`UCameraShakePattern`：几条正弦叠加+`(1-t)^2`衰减，每次随机相位。`IsFinishedImpl`必须自己按已过时间返回，否则基类认为立刻结束。
- 尺寸/时长/速度都是`UPROPERTY(EditAnywhere)`，单位为scale=1时的cm/秒，`effectScale`整体缩放。

## 依赖关系

- 依赖：`/Engine/BasicShapes/Sphere`、`/Game/Asset/Core/Effects/Explosion/ExplosionFire`、`ExplosionSmoke`、`Mod/ModAssetSubsystem`(`LoadClassOf`)、`UForeverExplosionShake`。
- 被谁依赖：`UForeverAssetFrameworkComponent::ApplySpawnEffect`；武器脚本通过`spawn_effect`的`effect`字段指定蓝图类(如`/Game/Asset/Basic/Effects/Weapon/BP_BulletImpact`、`BP_GrenadeExplosion`)。打开特效的蓝图子类只覆盖`UPROPERTY(EditAnywhere)`参数时仍是本类流程；mod也可以用自己的任意Actor类做特效。
