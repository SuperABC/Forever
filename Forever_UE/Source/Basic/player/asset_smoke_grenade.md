# asset_smoke_grenade.h / asset_smoke_grenade.cpp

## 职责

`SmokeGrenadeAsset`(`asset_smoke_grenade`)：烟雾弹，投掷物。

## 关键设计

- `mobility=Object`(能拿在手上、放进容器，不能挂肩膀)、`weight=0.4`、`size=0.3`、`throwable=true`；`GetDisplay()`返回"烟雾弹"。
- 网格 `/Game/Asset/Basic/Weapon/Mesh/SM_Weapon_SmokeGrenade`(真实尺寸，`meshScale=1`)。
- `milestoneNames={"asset_smoke_grenade"}`，脚本`Resource/Story/asset_smoke_grenade.script`：扔出去2秒后用`spawn_effect`在原地生成烟雾特效`/Game/Asset/Basic/Effects/Weapon/BP_SmokeGrenadeSmoke`(`Tools/Internal/make_smoke_effect.py`生成：喷18秒、约26秒散尽)，再过20秒(扔出后共22秒)销毁弹体。烟只是视觉效果，不挡子弹也不影响市民的视线。
- `GetName()`必须全局唯一：`GetType()`+id现拼，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`player/asset_mod.h`。
- 被谁依赖：`basic.cpp`注册；`Core/player/asset.h`消费。