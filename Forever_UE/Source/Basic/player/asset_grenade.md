# asset_grenade.h / asset_grenade.cpp

## 职责

`GrenadeAsset`(`asset_grenade`)：手雷，投掷物。

## 关键设计

- `mobility=Object`(能拿在手上、放进容器，不能挂肩膀)、`weight=0.4`、`size=0.3`、`throwable=true`；`GetDisplay()`返回"手雷"。
- 网格 `/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_Grenade`，`meshScale=1`。
- `milestoneNames={"asset_grenade"}`，脚本`Resource/Story/asset_grenade.script`：`throw_asset`(记下`$$local.thrower`)→3现实秒引信(`create_timer` mode `real`)→`spawn_effect`(蓝图`/Game/Asset/Basic/Effects/Weapon/BP_GrenadeExplosion`，由`Tools/Internal/make_effect_blueprints.py`生成；没有就无特效并打Warning)+`area_damage`(半径500cm、中心伤害150、判断遮挡、线性衰减，凶手=投掷者)+`destroy_asset`。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 参数

- `--script a,b`：额外挂的剧情脚本(文件名不带扩展名，按`resource_paths`查找)，构造时用`ModArgs::GetList("script")`读进`extraScripts`，`SetProperty()`里追加到`milestoneNames`后面(原有脚本不变)。约定见`Source/Dependence/common/mod.md`"约定参数"。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/asset.h`消费。