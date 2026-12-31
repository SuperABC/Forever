# ParkedVehicleProxy.h / ParkedVehicleProxy.cpp

## 职责

`AParkedVehicleProxy`：停车位上没人用的车的**替身**。只有外观和一个碰撞盒，
没有物理模拟、Chaos 载具组件、车轮动画、选项触发盒，也不 Tick。路口附近几十辆停着的车如果都是完整的
`AVehicleElement`(每辆一套 Chaos 模拟 + 动画 + 动态刚体)，游戏线程的物理和动画开销很大；用替身省掉这些开销。
什么时候用替身、什么时候换回真车由 `UForeverTrafficFrameworkComponent` 决定(见其 .md"停车替身")。
有 AI 司机的车不换替身；AI 开到地方停稳后司机由交通组件收回，车进入驻车，之后按同样的条件换回替身。

## 关键设计

- **不认识具体车型**：外观从一个真车实例上按组件记下来(`CaptureLook`)：所有可见的骨骼网格/静态网格组件的资产、
  材质(动态材质实例取父材质)、相对车辆根的变换、静态网格的自定义图元数据(灯罩亮度在下标 0，停着的车是灭的)、投影开关，
  外加车身骨骼网格的本地包围盒。灯光、相机、弹簧臂这些不记。对任何 mod 的载具蓝图都一样。
- **外观**：骨骼网格按 `bRenderStatic`(参考姿势当静态网格画，不蒙皮、不跑动画、不 Tick)；静态网格照原样。全部无碰撞。
- **碰撞**：一个按车身包围盒的 `UBoxComponent`，预设和真车一样是 `Vehicle`(对象类型载具)，不模拟物理：
  AI 车的障碍扫描(`ComputeTrafficLimit`→`ScanObstacles`，查`ECC_Pawn`+`ECC_Vehicle`)照样会刹车，生成车辆的占位检测照样避开，
  市民绕车也认它(`ACitizenController::FindVehicleAhead`查`ECC_Vehicle`)。**它不挡人**：`Vehicle`预设对`Pawn`是Ignore，
  真车也是靠`AVehicleElement::PushNearbyCharacters`推人，替身没有这一步，玩家/市民可以直接穿过替身(玩家走到20米内会换成真车)。
- **被车撞**：盒子开了 `NotifyRigidBodyCollision`，被 `AVehicleElement` 撞到就记一下(`ConsumeHit`)，交通组件下一帧把它换成真车，
  之后就能被推动。撞的那一帧是硬碰(真车是动态刚体，可以直接被推)。
- **渐显渐隐**：带 `UStreamFadeComponent`(和真车同一个)，流式进入时渐显、离相机远了渐隐后销毁；真车和替身互换时不渐变，同一帧换：替身换真车时真车`ShowNow`直接完全显示，真车换替身时替身不`Appear`。

## 依赖关系

- 依赖：`Element/VehicleElement.h`(`GetCarMesh`)、`Element/StreamFadeComponent.h`。
- 被谁依赖：`UForeverTrafficFrameworkComponent`(生成、互换、销毁)、`ACitizenController`(绕车)。
