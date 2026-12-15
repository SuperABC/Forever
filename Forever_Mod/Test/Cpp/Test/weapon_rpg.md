# weapon_rpg.h / weapon_rpg.cpp

## 职责

`RpgWeapon`(`weapon_rpg`)：RPG-7火箭筒。单发(弹匣1、换弹3秒、不全自动)，**射线本身不造成任何伤害**，只为给脚本提供瞄准点；真正的火箭弹是开火时脚本放出的独立蓝图Actor。

2026-12-11 连同`asset_rpg`、`asset_ammo_rpg`、脚本和全部资产从Basic/主工程搬进Test工程，用来验证外部武器mod(含武器HUD)能跑通。mod id没变。

## 关键设计

- 字段含义见`Forever_UE/Source/Dependence/player/weapon_mod.md`。`fireMode=Hitscan`、`pelletCount=1`、`maxRange=50000`(500米，瞄准点射线最远距离)、`baseSpread=0`、`fireRate=1`、`magazineCapacity=1`、`reloadDuration=3`、`ammoType="asset_ammo_rpg"`，后坐力很大(俯仰5~7、左右+-1)。
- **开火**(`Forever_Mod/Test/Resource/weapon_rpg.script`，`milestoneNames={"weapon_rpg"}`)：UE层只发`weapon_fire`(`fire`枪口位置、`direction`枪口→瞄准点的单位方向、`hit`瞄准射线交点等)→脚本记下开火者/武器(`self.user.shooter`/`self.user.weapon`)、播发射声、`spawn_actor`在枪口放`/Test/RPG7/Actor/BP_RPG7Rocket`。
- **火箭弹是普通蓝图**(父类Actor，同坦克炮弹，`Forever_Mod/Test/UE/Test/Scripts/make_rpg_blueprints.py`生成)：出膛1500厘米/秒，Tick里每秒加速6000到9000为止；**有下坠**(2026-12-15，重力系数0.15，`make_rpg_blueprints.py`的`GRAVITY_SCALE`)：弹头跟着速度方向低头，平射时50米低1.5米、100米3.9米、200米9.9米、400米27米(引擎里60帧试飞量的)；加速是沿当前速度方向的，起步慢的那段低头后推力也往下，所以下坠比同系数的匀速炮弹大；尾烟/尾焰是两个Niagara，飞行声循环播放，是3D的(2026-12-15)：组件`FlightSound`配衰减设置`/Test/RPG7/Sound/SA_RocketFlight`，跟着火箭弹飞远变小(20米内原音量，400米处-50分贝，数值在`make_rpg_blueprints.py`的`FLIGHT_ATTENUATION`)，发射声仍是脚本在枪口播的2D声；8秒没撞到东西就消失。撞到东西时登记`position`(撞击点)、`normal`、`center`(撞击点沿法线外推10厘米，判遮挡的射线不被贴着的墙挡住)，再`ApplyChange`：`spawn_effect`(复用坦克的`BP_ShellExplosion`)、`sound_effect`(`rocket_explosion`)、`area_damage`(半径800厘米、中心伤害250、判遮挡；凶手/武器取`$$self.user.shooter`/`$$self.user.weapon`，`$$self`就是本脚本)，然后销毁自己。原来主程序里专门的C++火箭弹类`AForeverRocketProjectile`已删。
- **HUD**：`hudWidgetPath`=`/Test/RPG7/UI/WBP_RpgHud`(`Scripts/make_rpg_hud.py`生成，复用主工程`Tools/Internal/make_weapon_huds.py`)：瞄准时显示V形标记+三条测距刻度(按现在的下坠，从上到下约对应30、185、400米，把刻度对准目标发射；1080p、默认90度视野下算的)，右上角弹药，换弹进度条。
- **模型**：`firstPersonMeshPath`=`/Test/RPG7/StaticMeshes/SM_RPG7_Launcher`(单个StaticMesh，**空发射器**，不带火箭弹)。由`Scripts/split_rpg7.py`从Fab下载的`rpg7.glb`拆出(原模型发射器+火箭弹摆在一个"爆炸图"里)，`Scripts/import_rpg7.py`导入。模型原点在发射器尾端枪管轴线上、枪口朝+X，长95.7cm，`modelScale=1`，`muzzleOffsetX=96`(管口)，`anchorOffset*`=0；`attachOffset`=(-24, 7.5, 15)(瞄准时比步枪靠后模型长度的1/4、靠右模型宽度的一半、高15)；`backOffset`=(-5, 4-13.6, -32)：背着时比步枪降低模型长度的1/3(32)、向背部中心平移模型宽度的一半(13.6，宽度按背着时的侧向范围约27估)。
- 开局在背包里(不挂肩膀)，`test.script`给10发`asset_ammo_rpg`，从背包拖到肩膀再按1/2切换，见`Forever_UE/Source/Forever/Player/ForeverCharacter.md`。

## 依赖关系

- 依赖：`player/weapon_mod.h`(Dependence)。
- 被谁依赖：`mod_test.cpp`注册(存在依赖`asset_ammo_rpg`；`asset_rpg`依赖它)；主程序`Core/player/weapon.h`消费；`Source/Forever/Player/ForeverWeaponComponent`读数值。
