# WaterSplash

碰水时溅起的水花：贴图、材质和五个粒子系统，全在 `Content/Asset/Effects/Water/` 下。谁来放、什么时候放见
`Source/Forever/Framework/ForeverSplashFrameworkComponent.md`。

| 资产 | 内容 |
|---|---|
| `T_WaterSplash` | 512 见方，2×2 四种水花精灵：一簇细水滴、几颗大水滴、一大把很细的水珠、一片被甩起来的水。每个粒子随机挑一格 |
| `M_WaterSplash` | 受光的半透明(亮度跟着太阳、天光、夜晚走)，贴着别的东西时按深度淡出，落到水位以下一米再往下淡掉 |
| `NS_WaterSplashSmall` | 脚步、小物件 |
| `NS_WaterSplashBullet` | 子弹：又细又高的一股 |
| `NS_WaterSplashMedium` | 人跳进水里 |
| `NS_WaterSplashLarge` | 车掉进水里、水面附近的爆炸 |
| `NS_WaterSpray` | 有方向的喷溅(船头两侧)：往自己的 -X 方向斜着甩出去 |

## 运行（编辑器必须关闭）

```
..\bpy_env\Scripts\python.exe make_splash_textures.py <临时目录>
set WATER_SPLASH_TEX_DIR=<上面的目录>
UnrealEditor-Cmd.exe C:/Workspace/UE5/Projects/Forever/Forever_UE/Forever.uproject -ExecutePythonScript=C:/Workspace/UE5/Projects/Forever/Forever_UE/Tools/Internal/WaterSplash/build_splash_assets.py -unattended -nosplash -nosound -stdout -FullStdOutLogOutput
```

- 日志前缀 `WATERSPLASH`，最后一行 `done ok` 才算成功。可重复运行。
- `MPC_Water` 要先有(`Tools/Internal/WaterMaterial/build_water_assets.py`)：材质读它的 `WaterBaseLevel`。
- 脚本顺手删掉旧的船尾水花资产(`/Game/Asset/Effects/Vehicle` 下的 `NS_BoatFoam`、`NS_BoatSpray`、`M_BoatWake`)。

## 做法

- 粒子系统从引擎模板 `FountainLightweight`(轻量/无状态发射器)各复制一份，用 `unreal.ForeverAssetTools.set_subobject_property` 改发射器各模块的参数
  (Sample 坦克的排气烟、烟雾弹也是这么做的)。每个系统的参数就是脚本里 `SYSTEMS` 表的一行：个数、寿命、大小、初速、锥角、倾斜、阻力、大小变化、透明度。
- 都是"第 0 秒喷出一把、不循环"，放完自己回收。C++ 在水面上要溅的地方放一团，整体大小按强度缩放。
- 精灵是"一簇水滴"的图，粒子个数就是簇数；簇本身不大、甩出去只散开一点，靠个数多把水花撑起来。
- **贴图里没有整团的雾**：第一版有一格是软的雾团，飞起来像一团烟不像水。水花看着像水靠的是一颗颗分得开的亮点。
- **材质是受光的**：原来船尾的粒子材质是不受光的叠加发光，夜里也一样亮，从哪看都是一团发光的球。
