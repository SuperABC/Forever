# ForeverPlacementComponent

`UForeverPlacementComponent`挂在`AForeverCharacter`上，负责从背包往场景摆放物品和按住`E`拿回场景物品。
它不持有`Asset`所有权，`Asset`仍是Core普通对象。

## 摆放

- 背包面板里的“放置”按钮只对**当前直接拿在左手/右手**的`Object`或`Fixture`显示；选中肩膀、背包、容器里的子物品不显示。
  点击后先关面板，再调用`BeginPlacement(asset)`。物品留在手里。
- 进入后画面进入和武器瞄准相同的越肩镜头位：`AForeverCharacter::SetObjectAimCameraActive`只让`bObjectAimActive`参与
  `cameraBoom`的目标偏移/臂长和面朝镜头规则，**不把`bIsAiming`设true**，也不使用武器`aimFov`。
  此状态禁用武器瞄准、开火、换弹、切换肩膀武器和投掷。
- 屏幕中心沿镜头方向、`interactionRangeCm=1000`cm作射线；没有交点：隐藏预览、不可确认。命中后用`ImpactNormal`判定：
  `Normal.Z > 0.5`算地面，否则算墙面。
- 地面：把包围盒底面中心放到交点；物体先绕自身Up转当前视角yaw(含R附加转角)，再把局部Up对齐交点法线，
  这样底面法线(-Z)与表面法线反向、底面紧贴交点所在的面；`AssetGround`的pitch/roll也会保存。
- 可悬挂的`Fixture`(`AssetMod::hangable=true`)瞄到墙面时**不向下找地面**：直接从墙面交点悬挂，选四个侧面中
  外法线朝墙(-墙面命中法线)、且相对当前视角yaw转角最小的朝向，把该侧面中心放到交点。朝向只绕Z轴，不倾斜。
- 预览使用和最终物品相同的`AAssetElement::LoadModel`模型/缩放/方位，所有材质换成同一个**不透明**灰色
  `/Game/Asset/Core/Common/Material/PureColor`动态材质实例(`Color=0.36`；不能用只在编辑器里有的引擎调试材质，
  打包版运行时`LoadObject`拿不到)；无效位置不显示预览，有阻挡时仍显示灰色预览但不可确认。
- 不可悬挂的Fixture/普通Object瞄到墙面：从交点沿视线往镜头方向退`hitBackoffCm=2`cm，再竖直向下最多`supportProbeCm=200`cm找地面或其它物品；
  2m内没找到就隐藏预览、不可确认。找到后物体会落在墙前的这个支撑点上(不是在墙面高度上)，朝向只绕Z轴，不按斜面滚转。
- 墙面朝向：默认`X`“对齐墙壁：开”，在四个侧面(+X/-X/+Y/-Y)里选外法线朝墙(-墙面命中法线)、且相对当前视角yaw
  转角最小的朝向(含R附加转角，仍只绕Z轴)；`X`关时保持当前视角yaw。随后把旋转后的OBB在墙面法线上的精确投影
  推到墙外侧，使墙面一侧与命中点对齐且不穿进墙；不能拿世界轴对齐AABB的Min/Max来推(墙不平行坐标轴时会多留几十厘米)。
  `R`每次额外转90°。
- 用带旋转的包围盒(每条轴内缩0.5cm接触余量)做`OverlapBlockingTestByChannel`；碰撞或宿主非法时不可确认。
  该重叠查询**不忽略玩家自己的胶囊**，候选位置和玩家重叠时不能放置，避免摆下的大件把自己卡住。
  候选位置必须在当前房间；房间外都归`Player::worldAssets`。
- 左键确认：从手移除→放当前`Room::assets`或`worldAssets`→写`AssetGround`→`SpawnWorldAsset`。
  普通Object落地后照常物理；Fixture是不模拟物理、可阻挡的`AAssetElement`。失败把物品退回原手、位置和所有权恢复。
- Esc、重新打开界面、死亡、换Pawn/上车、EndPlay都取消：只销毁预览并恢复镜头，物品仍在原手。

## 按住 E 拿回

- 新增按键`PickupAsset`，默认E，按下/松开分别走`PickupPressed/PickupReleased`。按下进入同一个对象瞄准镜头位，
  不与摆放状态同时生效。
- 按住时屏幕中心`interactionRangeCm=1000`cm射线命中当前房间根或`worldAssets`中的Object/Fixture，就给这个Actor
临时换上同一份`PureColor`不透明灰色动态材质实例作为提示；目标离开/超过10m/不是可拿物品即恢复原材质。
- **松开**时重新取此刻中心线命中目标并尝试`InventoryTransfer::Transfer`到手上：不走`StoreAsset`，不会自动进背包。
  单手物先看右手，右手占用再看左手，都满失败；双手物要求两手都空。成功发`get_asset`，失败不改场景。
- 不打开背包、不往MeetOptions加“拿起”选项。

## 输入与HUD

- `PickupAsset`默认E；`TogglePlacementAlign`默认X；`R`沿用`ReloadWeapon`输入，在摆放中由Character转发成旋转90°。
- 摆放/按住E的屏幕提示已关闭：`GetHudText()`仍保存内部状态，但HUD不再画它，也不再用屏幕日志显示失败原因。
- 镜头进入的是对象瞄准镜头位，`AForeverCharacter::IsAiming()`仍只表示武器/投掷物瞄准。
