# weapon_camera.h / weapon_camera.cpp

## 职责

`CameraWeapon`(`weapon_camera`)：weapon域的默认实现之一。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。四把枪的数值差异：

| 武器 | 伤害 | 射速(秒/发) | 全自动 | 射程(cm) | 散射(度) | 弹匣 | 换弹(秒) |
|---|---|---|---|---|---|---|---|
| 手枪 | 20 | 0.2 | 否 | 5000 | 0 | 8 | 2 |
| 步枪 | 40 | 0.1 | 是 | 10000 | 0 | 30 | 1.5 |
| 霰弹枪 | 90 | 0.9 | 否 | 2500 | 2.5 | 6 | 2.5 |
| 狙击枪 | 150 | 1.5 | 否 | 30000 | 0 | 5 | 3 |

- **霰弹枪**一次开火只有一条射线：`WeaponMod`还没有"一次射出多颗弹丸"的字段，用单发高伤害+小散射近似。

- **后坐力**逐枪调：手枪轻(俯仰1.2~2、左右+-1.2)，步枪连发时准心明显上爬(0.8~1.5、+-0.8)，霰弹枪单发大(3~4.5、+-1.5)，狙击枪单发很大、左右漂得少(4~6、+-0.8)，仿PUBG手感，具体数值留给PIE里试。

- **模型**用`Weapons_Free`资源包的Actor Blueprint(`firstPersonMeshPath`以`_C`结尾)；资源包的模型比真实尺寸大得多，用`modelScale`缩放(手枪0.25、步枪/霰弹枪0.4、狙击枪0.6)。`attachOffset*`/`backOffset*`/`muzzleOffset*`是在Core基础位置上的微调；霰弹枪和狙击枪的3D变换先沿用步枪的数值，后面按模型实际大小再调。

- **`ammoType`**对应`Basic/player`里的备弹资产(`asset_ammo_pistol`/`rifle`/`shotgun`/`sniper`)，换弹时从背包按这个type扣减。

## 参数
- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

- **HUD**(2026-12-11)：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_CameraHud`(`Tools/Internal/make_weapon_huds.py`生成)，瞄准时显示四角取景框+中心对焦框，没有弹药和换弹；重写开火回调`OnFire`：开火那一帧隐藏手上的相机模型(照片里没有它，两帧后恢复)，屏幕全白再0.5秒渐隐(快门闪白)，瞄准时模型正常显示；右上角弹药(弹夹 / 备弹)、换弹进度条是各HUD共有的。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。

## 补充说明
- 相机是`FireMode::Custom`，没有武器脚本(不发`weapon_fire`)、没有伤害。

## CameraWeapon(相机)

`weapon_camera`：`fireMode=Custom`、`magazineCapacity=0`(不用弹药)、无伤害/散射/后坐力，模型是`/Game/3rdParty/Digital_Camera_3D_Model_–_Low_Poly_DSLR/StaticMeshes/15_camera`(目录名里是en dash，镜头朝+X)。`modelScale`/`backOffset`等3D变换按模型实际大小调过。目前能背在身上、右键瞄准，开火走`OnFire`：向Core发`Post "screen capture" {"name":"photo"}`，截图存到截屏文件夹的`photo_<时间戳>.png`(config.json的`screenshot_path`，配置界面Resource screen里设；没设置是`<项目>/Saved/Photos`)，见`ForeverWeaponComponent.md`和`Core/common/implement.md`。
