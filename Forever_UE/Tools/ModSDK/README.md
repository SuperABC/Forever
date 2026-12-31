# Forever mod 蓝图 SDK

给 mod 作者用：让你的 mod 带上自己的 UE 资产(模型、材质、特效)和**父类在游戏里的蓝图**(载具、特效、炮弹等)，打成游戏能加载的 pak。

SDK 里没有游戏的源码，也不需要编译任何 C++。它是一个现成的 UE 工程模板，里面带着游戏的类(一个预编译的编辑器模块 `UnrealEditor-Forever.dll`)，所以在这个工程的编辑器里能选到游戏的类当父类、能调用游戏提供的蓝图函数。

不带 UE 资产的 mod(只有 dll 和脚本)用不到这个 SDK，见 mod 开发总说明。

## 需要什么

- Unreal Engine **5.7**(Epic Games Launcher 安装的版本)，和游戏用的版本一致。
- 不需要 Visual Studio。

## 新建一个 mod 工程

```powershell
powershell -ExecutionPolicy Bypass -File new_mod_project.ps1 -Name MyMod -Destination D:\Mods
```

得到 `D:\Mods\MyMod\`：

| 路径 | 是什么 |
|---|---|
| `MyMod.uproject` | 双击用 UE 5.7 打开。问要不要重新编译时选"否"(模块是预编译好的，没有源码可编) |
| `Plugins\MyMod\Content\` | **你的资产都放这里**。游戏里的路径是 `/MyMod/...`，例如 `Plugins\MyMod\Content\Tank\BP_Tank.uasset` 是 `/MyMod/Tank/BP_Tank` |
| `Binaries\Win64\` | 游戏的类(`UnrealEditor-Forever.dll`)和它的蓝图接口版本号(`ForeverBlueprintVersion.txt`)。不要改 |
| `Config\DefaultEngine.ini` | 和游戏一致的渲染设置、碰撞预设。不要改里面已有的段，否则 cook 出来的材质和游戏对不上 |
| `pak.bat` | 打包脚本 |

名字(`MyMod`)同时是工程名、插件名和资产路径的第一段，只能用字母、数字、下划线。定了就不要改：蓝图和材质里互相引用的路径都带着它。

## 做蓝图

在内容浏览器的 `Plugins/MyMod Content` 下新建蓝图类，父类搜游戏里的类，例如：

- `VehicleElement`：载具。重写 `ControlMove`/`ControlDrive`/`ControlBrake`/`ControlPrimary` 等事件决定怎么开，调用 `DriveWheelsAtSpeed`、`SetBoneTransform`、`SetBoneChainPhase`、`SendVehicleAction` 等函数。
- `ForeverExplosionEffect`：爆炸特效(只改参数)。
- `ModWidget`：界面(控件蓝图 / Widget Blueprint，HUD、面板、准星)。新建控件蓝图时父类选它。里面能用 `GetOwnerActor`(打开这个界面的 Actor)、`ApplyChange`、`EvaluateNumber`/`EvaluateString`/`EvaluateBool`(读脚本变量，参数是脚本表达式，如 `$$self.hp / $$self.max_hp`)、`CloseSelf`，类默认值 `Initial Focus` 填打开时拿键盘焦点的控件名。显示它有三种办法：载具蓝图类默认值的 `Hud Widget Class`(玩家上车自动显示、下车自动关)；任何蓝图调 `Mod Widget Library` 的 `ShowWidget`/`HideWidget`；脚本里用 `open_widget`/`close_widget`。
- 普通的 `Actor`：炮弹、自己做的特效等。任何蓝图都能调 `Forever Change Library` 里的 `ApplyChange`(直接执行任意一种 Change)、`SendScriptEvent`(给所属脚本发事件)。

蓝图的路径写进你的 mod(C++ dll)或脚本里：载具 mod 的 `blueprintPath = "/MyMod/Tank/BP_Tank"`，脚本里 `spawn_actor` 的 `assetPath`、`spawn_effect` 的 `effect` 字段写 `"/MyMod/Tank/BP_Shell"`。哪个字段能填网格、哪个必须是继承某个父类的蓝图(载具、路灯、门)，见 `Source/Dependence/common/mod.md`“资产路径规则”。

打开工程时日志里有一批 `CDO Constructor (...): Failed to find /Game/...`，是游戏的类默认引用的资产(输入、材质等)不在你的工程里，不影响做蓝图和打包。

## 打包

关掉编辑器，运行工程根目录的 `pak.bat`。它会 cook 整个工程，把 `Plugins\MyMod\Content` 的内容打成 `Plugins\MyMod_Pak\MyMod.pak`。

引擎不在默认位置时先设环境变量：`set UE_ENGINE_DIR=D:\Epic\UE_5.7`。

## 让游戏加载

发布 mod 时带上 `Plugins\MyMod_Pak\MyMod.pak`(文件名不能改)。玩家在游戏的配置文件 `resource_paths` 里加上放这个 pak 的目录(或它的上级目录)，游戏开局时会挂载它。

## 蓝图接口版本

`pak.bat` 会把 `Binaries\Win64\ForeverBlueprintVersion.txt` 里的版本号打进 pak。游戏挂载 pak 时拿它和自己的版本号比，**不一样就拒绝挂载**(日志里有一条 `mod pak rejected` 的错误，这个 mod 的 UE 资产全部不可用)。

游戏更新后如果蓝图接口版本变了：换成新版 SDK 的 `Binaries\Win64`(整个目录覆盖)，用编辑器打开工程确认蓝图都还能编译，再重新运行 `pak.bat`。

## 限制

- **不能加新的 UE C++ 类**。蓝图只能用游戏已有的类和函数；需要新的行为时只能用蓝图节点实现，或者向游戏提需求。
- **不要硬引用游戏自己的资产**(路径以 `/Game/` 开头的材质、网格等)：它们不在 SDK 里，在你的工程里是空引用，cook 时会报错或被置空。要用就在脚本里按路径字符串写(例如音效 `"/Game/Asset/Core/Sound/pistol"`)，或者自己做一份放在插件里。引擎自带的资产(`/Engine/...`、引擎插件里的)可以引用，但只有游戏的包里也有它时运行时才找得到。
- **这个工程只用来做资产和打包**，不能在里面运行游戏。要看效果得打成 pak 用游戏加载。
- 游戏的场景亮度很高(白天上万尼特)：发光的粒子特效颜色值要给到上万才看得见。
