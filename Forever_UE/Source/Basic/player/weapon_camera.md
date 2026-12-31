# weapon_camera.h / weapon_camera.cpp

## 职责

`CameraWeapon`(`weapon_camera`)：相机，weapon域的默认实现之一。不是武器，开火只截屏。

## 关键设计

- 字段含义见`Dependence/player/weapon_mod.md`。`fireMode=Custom`、`fireRate=1`、`magazineCapacity=0`(不用弹药)、`maxRange=0`、无散射/后坐力、`reloadDuration=0`。
- `SetProperty()`不设武器脚本，`milestoneNames`只来自`--script`追加的脚本。`OnFire(RequestHandle*)`向Core发`Post "screen capture" {"name":"photo"}`，由UE层存到截屏文件夹的`photo_<时间戳>.png`(玩家设置里的截屏路径，设置界面"文件"页改；没设置是`<项目Saved>/Photos`)，见`ForeverWeaponComponent.md`和`Core/common/implement.md`。
- **模型**是自制静态网格`/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Camera`(`assetPath`，镜头朝+X，真实尺寸所以`modelScale=1`，有`sight`/`muzzle`插槽、没有`grip`)；`attachOffset`/`backOffset`等3D变换是按模型算的微调值。
- **HUD**：`hudWidgetPath`=`/Game/Blueprint/UI/Weapon/WBP_CameraHud`(`Tools/Internal/make_weapon_huds.py`生成)。瞄准时显示四角取景框+中心对焦框，没有弹药和换弹显示；相机HUD的蓝图重写了开火回调`OnFire`：开火那一帧隐藏手上的相机模型(`HIDE_FRAMES`帧后恢复，照片里没有相机)，屏幕全白再在0.5秒内渐隐(快门闪白)。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。例：新手教学`config_tutorial.json`给它挂中继脚本，把只发给本实体脚本的事件用`global_message`转给主线。

## 依赖关系

- 依赖：`player/weapon_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。
