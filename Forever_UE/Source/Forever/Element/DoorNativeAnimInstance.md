# DoorNativeAnimInstance：不用动画蓝图的门动画

自制的门(`/Game/Asset/Basic/Door/Mesh/SKM_Door_*`，`Tools/Internal/Props/fam_door.py`)都用它：门蓝图(`/Game/Asset/Basic/Door/Actor/BP_Door_*`，`Tools/Internal/Props/make_door_actors.py`生成)的 `DoorMesh` 动画类选它。
`/Script/Forever.DoorNativeAnimInstance`，不需要再给每扇门做动画蓝图。

- 继承 `UDoorAnimInstance`，`ADoorElement` 照常每帧写 `OpenProgress`、`OpenSide`。
- 重写动画代理的 `Evaluate`(同 `VehicleWheelAnimInstance` 的做法)，按骨骼名驱动：
  - 名字以 `leaf` 开头：平开门扇，绕竖轴转。单开门一根 `leaf`，双开门 `leaf_l`、`leaf_r`。骨骼放在合页那条竖边上；合页在门洞哪一侧由骨骼的 X 坐标判断。
  - 名字是 `panel`：上掀门板，绕门洞宽度方向的轴翻到水平。骨骼放在门板顶边。
- 往哪边开：转完以后门扇伸出去的方向和 `OpenSide` 同侧(远离来人)。全开角度 `MaxAngle` 默认 90°，开合度做了缓入缓出。
- 骨骼只有位置、不带旋转(`flib` 的 `joint`)。门组件按洞口非均匀缩放：平开门的厚度跟宽度走、上掀门的厚度跟高度走(`DoorSpec::thicknessFollowsHeight`)，转起来才不变形。

要做别的开法(推拉、卷帘)仍然可以用动画蓝图，父类选 `DoorAnimInstance`，见 `DoorAnimInstance.md`。
