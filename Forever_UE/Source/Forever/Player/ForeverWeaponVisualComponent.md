# ForeverWeaponVisualComponent

武器可视化：肩膀槽位里有武器就生成模型、取下就删除；不瞄准时背在背后(绑脊柱骨骼，跟着动画)，瞄准时当前激活的那把举到枪口位置、枪口朝摄像机瞄准方向。**只是视觉**，开火判定仍然是 `UForeverWeaponComponent::Fire()` 从摄像机射出；武器网格的插槽只用于挂模型，不参与瞄准相机。

## 结构
- 作为 `AForeverCharacter` 的常驻组件，默认不 Tick(`bStartWithTickEnabled=false`)，`TickGroup=TG_PostPhysics`(角色这一帧移动完再摆)；`BeginShowing()` 才打开，现在由 `AForeverCharacter::PossessedBy` 开启、`UnPossessed` 调 `EndShowing()` 销毁全部模型(换人/上车时模型跟着玩家的肩膀走)。`EndPlay` 也调 `EndShowing`。
- 数据源 `GetShoulderAsset(slot)`：现在 = 被玩家占有时(`IsPlayerControlled`)读 `Player` 的左/右肩(`Player` 的肩膀是全局的)，否则没有。
- 武器 type(`asset->GetWeaponType()`，如 `weapon_pistol`)→ `FindDef` 临时构造 Core `Weapon` 读 `WeaponMod::assetPath`、`animPath`、`modelScale` 和各组偏移(`attachOffset`/`backOffset`/`anchorOffset`/`muzzleOffset`)，缓存到 `defCache`。`assetPath` 可以是静态网格、骨骼网格(`animPath`=动画)或 Actor 蓝图(整件武器，枪体+弹匣的相对位置在蓝图里，所以**不需要手动抄偏移**)。Basic 的武器都是自制的单个 StaticMesh(`/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_*`，`fam_weapon.py` 建模)，走 StaticMesh 这条路。
- 模型用 `ModProp::SpawnActor` 生成(Owner=角色，关碰撞、关 Tick)，缩放取 `WeaponMod::modelScale`。Basic 自制武器网格是真实尺寸(`modelScale=1`)；枪口位置取 `WeaponMod::muzzleOffset`，不从模型插槽算，`GetActiveMuzzleWorldLocation` 只用于开火事件的`fire`字段(不参与命中判定)。两个锚点默认是枪托=模型原点，`anchorOffset` 可整体挪锚点。

## 同步（背包没有变化事件，所以轮询）
`TickComponent` 每帧：
1. 左右肩的 `Asset*` 与缓存不同（装备/拖走/换成别的），或 actor 失效 → 重建那个槽位的模型，空了就删。
2. 手上正在用的武器（`UForeverWeaponComponent` 里能开火的那份）：`AForeverCharacter::ActivateShoulderWeapon` 会 `NotifyActivated(slot, asset)` 记下它是由哪个 Asset 装备出来的；激活槽位里的 `Asset*` 变了 → 自动 `ActivateShoulderWeapon(activeSlot)`（空=卸下，有枪=装备）。这保证拖走激活肩膀里的枪后手上的枪也跟着卸下。`EquipWeapon` 会把弹匣补满，只在 Asset 真正变化时才会发生；投掷物激活（`ClearWeapon` 但槽位没变）不会误触发。
3. 摆放。

## 摆放
- **背枪**：`AttachToComponent(GetMesh(), holsterBone)`，`holsterBone` 默认 `spine_03`；枪托(模型原点加`anchorOffset`)放在 `WeaponMod::backOffset`（相对该骨骼，角色朝向下的坐标 X前/Y右/Z上，写右肩的位置，左肩的枪自动取反 Y）；枪的姿势用组件的 `holsterRotationLeft/Right`（模型+X 枪口的朝向），内部按骨骼参考姿势朝向补偿（和 `AForeverCharacter::PlaceAvatar` 同一个办法）。找不到骨头时打到日志并回退挂胶囊根。
- **瞄准**（`IsAiming() && HasWeapon()`，只对激活的那把；投掷物瞄准时 `HasWeapon()==false`，枪留在背后）：挂到角色根，每帧设置相对变换——枪托固定在 `WeaponMod::attachOffset`（瞄准锚点），旋转取控制器俯仰（瞄准时角色偏航本来就跟摄像机），枪体从枪托向前延伸、绕枪托俯仰，所以不会向后穿进身体。
- **第一人称**：背枪对本人隐藏（`SetOwnerNoSee`），瞄准持枪可见。
- 没有手部动画/IK：瞄准时手臂仍是 Unarmed 动画，枪"悬"在手前。

## 要调的值（都是大概值）
- **每把武器各自**（`WeaponMod`，`Basic/player/weapon_*.cpp`，由 Core 决定）：`modelScale`；`attachOffsetX/Y/Z` = 瞄准锚点相对基础位置的微调；`backOffsetX/Y/Z` = 背枪锚点相对基础位置的微调(右肩，左肩取反 Y)。
- **组件上**（`UPROPERTY(EditAnywhere)`）：`holsterBone`、`holsterRotationLeft/Right`（背枪的姿势/朝向）。
- 生成模型时打一行日志 `scaled model size ... cm, x from ... to ...`，调缩放时对照这行的实测尺寸。

## 打包
武器资源只通过字符串路径引用，cook 追踪不到；`Config/DefaultGame.ini` 已经有 `+DirectoriesToAlwaysCook=(Path="/Game/Asset")`，武器网格在 `/Game/Asset/Basic/Weapon` 下，不需要额外配置。

## 锚点偏移 `anchorOffsetX/Y/Z`（WeaponMod）
"枪托"锚点默认是模型原点，`anchorOffsetX/Y/Z` 把它在**模型自己的坐标系里**挪一下（cm，缩放后的尺寸，X前/Y右/Z上）。背枪锚点（`backOffset`）和瞄准锚点（`attachOffset`）都是"把这个锚点放到目标位置"，所以锚点往下(-Z)挪=枪整体显示得更高，往上(+Z)=更低，往枪托方向(-X)=枪更靠前。Basic 里目前没有武器用它（只用 `attachOffset`/`backOffset` 微调）。

## 基础位置在 Core，mod 只微调
瞄准锚点和背枪锚点的**基础位置**由 Core 决定（`Core/player/weapon.cpp` 的 `kAimBase*`：瞄准 (20, 20, 40)，相对胶囊根；`kBackBase*`：背枪 (-22, 16, 12)，相对 `holsterBone`，右肩，左肩取反 Y）。`WeaponMod::attachOffset` / `backOffset` 只是基础位置上的微调，不填(0)就是基础位置；`Weapon` 的 getter 返回最终位置，UE 侧不再加。Basic 里手枪/步枪用这两个字段分别微调，另填 `muzzleOffsetX/Z`（枪口在模型坐标系里的位置，缩放后，用于开火事件的`fire`字段）；不用 `anchorOffset`。

## 依赖关系
- 依赖：`Core/player/asset.h`/`player.h`/`weapon.h`、`Mod/ModAssetSubsystem`、`Element/ModProp`、`Player/ForeverCharacter`、`Player/ForeverWeaponComponent`。
- 被依赖：`AForeverCharacter`(常驻子对象，`ActivateShoulderWeapon`调`NotifyActivated`)、`UForeverWeaponComponent`(开火时取`fire`/`asset`位置)。
