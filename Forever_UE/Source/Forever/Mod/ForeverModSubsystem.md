# ForeverModSubsystem

## 职责
负责mod的发现和mod自带UE内容(Plugin/Pak)的挂载。**不负责mod dll的加载和Factory注册**——那是Core的`Registry`单例的事(每局开始`Registry::RefreshMods()`，见`Source/Core/common/registry.md`)。

- `Initialize()`在GameInstance启动时只做纯发现：读取这个进程的配置文件(`GetConfigFilePath()`，见下"命令行配置文件")，`dll_paths`缺失时回退扫描`../Forever_Mod`(`resource_paths`不回退，没配置就是没有)，把结果写进`Config`静态状态供配置界面UI展示，不做任何挂载。`ReadConfig`对缺失/无效文件只留空状态不报错，所以回退按"结果为空"判定；`Config`内部的警告走`std::cerr`，不一定进`Forever.log`，这里另用`UE_LOG`打印诊断。
- `MountModContent(FString& OutFailure)`挂载mod自带的UE内容并返回是否成功。菜单开局在`UForeverConfigBridgeSubsystem::StartGame`校验通过后、`OpenLevel`之前调用；读档在`ApplyPendingLoad`应用存档的mod集合后调用；`AForeverFrameworkActor::BeginPlay`在`ApplyPendingLoad`后还会调用一次，覆盖编辑器里直接PIE打开World关卡(没走菜单也没读档)的入口。该调用可以重复：已挂载过的Plugin/Pak按挂载点(`mountedMountPoints`)跳过。

## 关键设计
- **挂载mod自己的UE资产Plugin**(`MountModContent()`)：按`WITH_EDITOR`分两条路径：
  - Editor/PIE：对每个`.uplugin`算出`Content`目录，`FPackageName::RegisterMountPoint(TEXT("/")+pluginName+TEXT("/"), contentDir)`+`IAssetRegistry::ScanPathsSynchronous`，不需要cook/pak，不需要在主`.uproject`的`Plugins`列表里启用。
  - 打包/Shipping：对每个`.pak`用`FCoreDelegates::MountPaksEx`挂载，再`RegisterMountPoint`到固定写死的`"../../../"+pluginName+"/Content/"`(`UnrealPak`打包内部路径约定，mod自己的`pak.bat`生成filelist时必须对得上)，外加`FShaderCodeLibrary::OpenLibrary`。**`RegisterMountPoint`不能靠`MountPaksEx.Execute()`的返回值gate**——pak挂载成功时这个返回值仍可能是`false`，`RegisterMountPoint`本身是幂等的纯注册操作，挂完就应该紧接着做。
  - 为什么必须是Plugin而不是普通文件夹：UE资产只能通过已注册的挂载点访问，原始文件夹不是合法的挂载对象。详见`Source/Core/common/config.md`"GetPlugins/GetPakFiles"一节。
- **`Initialize()`和`MountModContent()`拆成两阶段**：前者只读取/回退扫描，给配置界面(Story/Mod/Resource三screen)立刻有数据可展示；后者才有副作用，推迟到用户在配置界面点"开始游戏"、`ValidateAndStartGame`的依赖校验全部通过之后才执行，校验失败不会触碰任何真实状态。
- **用`UGameInstanceSubsystem`而不是塞进`AForeverPlayerGameMode::BeginPlay`**：参照`UForeverKeyBindingSubsystem`的既定模式，生命周期覆盖菜单关卡→`OpenLevel`切到`World.World`的整个过程，不受关卡切换影响。
- **这里不创建任何Factory、不创建mod实例**：mod能不能注册、参数能不能传到，由ModTest(`Source/Test/Mod`，枚举全部24个concept的mod、逐个创建实例跑`UnitTest`)和CoreTest的mods套件(Core的`Registry`认不认得)覆盖。在UE里重复做一遍只会让每个mod的命名计数器多走一格。

## 蓝图接口版本(2026-12-10)

mod 的 pak 里可以有父类在主程序里的蓝图(载具、特效)。这些蓝图是按某一版主程序的类 cook 的：主程序后来改了蓝图可见的函数或属性，旧 pak 里的蓝图要到运行中用到才出错。所以给"蓝图能用到的主程序接口"一个版本号，做法和 mod dll 的 `FOREVER_DEPENDENCE_VERSION` 一样：

- **版本号**：`Mod/ForeverBlueprintVersion.h` 的 `FOREVER_BLUEPRINT_VERSION`。什么时候加 1 写在那个头文件和 CONVENTIONS 第 3 节。
- **pak 里记版本**：mod 的 `pak.bat` 把打包时的版本号写进 pak 里的 `<插件>/Content/ForeverBlueprintVersion.txt`(一个整数)。版本号的来源是 mod 工程 `Binaries/Win64/ForeverBlueprintVersion.txt`：SDK 里随预编译模块一起带着；我们自己的迷你工程由 `update_forever_binaries.ps1` 从头文件读出来、和 dll 一起拷过去。
- **挂载时校验**(`MountModContent` 的打包分支)：pak 挂上之后、注册挂载点之前读这个文件(这时文件读得到、资产还加载不了)。版本不一致或没有这个文件 → 打一条 `mod pak rejected` 的 Error、`OnUnmountPak` 卸掉、不注册挂载点、记进 `GetRejectedPaks()`，并把可读原因拼进`OutFailure`、返回false。调用方必须阻止进入World：菜单开局会把原因显示为开局失败，读档会按`DataException`显示失败，不会进入一个“东西都在但看不见”的世界。同一个挂载点一旦拒绝，配置里仍保留它时重复开局也会继续失败，不能因为第二次不再走版本校验而放行。
- **没有版本文件也拒绝**：不是用 SDK 的 `pak.bat` 打的包无从判断，一律要求重新打。只有模型没有蓝图的 pak 也照此处理(规则简单，不去分析 pak 里有没有蓝图)。
- **编辑器/PIE 不校验**：那条路径挂的是插件的 `Content` 目录，蓝图没 cook，加载时按当前的类重新编译。
- **失败要显示**：以前只打日志、开局继续，结果mod的UE资产整体不可用却看不出原因；现在通过`OutFailure`回到现有的开局/读档错误界面(有人值守时弹框，`-unattended`写日志并以非0退出)。测试的 components 套件有一项"没有 pak 被拒绝"。

## 依赖关系
- 依赖：`Source/Core/common/config.h`(`Config::ReadConfig`/`GetMods`/`AddDllPath`/`GetPlugins`/`GetPakFiles`等)。
- 被谁依赖：`UForeverConfigBridgeSubsystem::StartGame`(依赖校验通过后调用，失败就返回、成功才写配置并`OpenLevel`)、`AForeverFrameworkActor::ApplyPendingLoad`(读档时应用存档的mod集合后调用)、`AForeverFrameworkActor::BeginPlay`(补直接PIE入口)。UE会在game instance启动时自动实例化所有`UGameInstanceSubsystem`，`Initialize()`不需要手动触发。

## 补充说明
- 回菜单后再开始游戏：一局结束时mod dll已经全部卸载(`Registry::UnloadMods`，见`AGENTS.md`第13节)，开局时`Registry::RefreshMods()`按当时的配置重新加载。所以菜单里新增、去掉、替换dll都会在下一局生效。

## 命令行配置文件(2026-11-30)

`Forever.exe <config路径>`：主程序只带一个参数，就是配置文件路径(把配置文件拖到程序图标/快捷方式上，Windows也是这样传)。编辑器里是`UnrealEditor Forever.uproject <config路径> -game`。
- `CaptureCommandLineConfig()`：`FForeverGameModule::StartupModule`里调用(commandlet不调)。逐个取参数(`FParse::Token`)，第一个不带`-`、以`.json`结尾(不分大小写)的就是配置文件：相对路径按启动目录解析成绝对路径记下，并把这个参数从命令行里删掉(`FCommandLine::Set`)。**必须删**：UE把第一个不带`-`的参数当成要打开的地图URL(`UGameEngine::Init`里读)，留着会去加载一张叫这个路径的地图。游戏模块在PreInit加载，早于引擎读地图参数。不检查文件是否存在：路径写错时读到的配置是空的，开局校验失败、按下面的规则报错。
- 不用再传地图参数：默认地图是Menu，菜单直接开局进World。
- `GetCommandLineConfigPath()`：上面记下的路径，没带时返回空。
- `GetConfigFilePath()`：这个进程用的配置文件——指定了就是它，否则`Resource/Config/config.json`。`Initialize`读它，`ReloadConfigFrom`失败时恢复它，配置界面"开始游戏"/"读取配置"也写回它。
- `ConsumeCommandLineStart()`：指定了config时`Initialize`置一个一次性标记。`AForeverMenuController::BeginPlay`取到它就不显示菜单，调`UForeverConfigBridgeSubsystem::StartGameWithCommandLineConfig`直接开局(校验、挂载、进World同"开始游戏"，但不写回配置文件)；失败走下面的`QuitCommandLineSession`退出程序，不显示菜单。`AForeverFrameworkActor::BeginPlay`也会取掉它(不经菜单直接打开World关卡时)。
- **这种进程不回菜单**：`IsCommandLineSession()`(命令行带了配置文件)为真时，凡是本来回菜单的地方都改成退出程序，不给用户在菜单里改这份配置(菜单的"开始游戏"/"读取配置"会写回它)：
  - 暂停界面"退出"、死亡界面"退出游戏"(`UPausePanelWidget::ExitToMainMenu`)：`QuitCommandLineSession(ctx, "")`正常退出。
  - 这一局出异常(`CoreGuard`本来回菜单显示错误)：`QuitCommandLineSession(world, 错误信息)`。
  - 开局失败(上一条)：`QuitCommandLineSession(this, 失败原因)`。
- `QuitCommandLineSession(worldContext, failure)`：failure为空时`UKismetSystemLibrary::QuitGame`(走玩家控制器的quit命令，PIE里只结束PIE)；非空时打Error日志，有人值守时`FMessageDialog`弹框显示原因(`-unattended`时不弹)，再`RequestExitWithStatus(false, 1)`以退出码1退出——测试据此判失败，不用停在菜单等超时。
- 没带配置文件时行为不变：进菜单，退出一局回菜单。
- 用途：测试用自己的`Source/Test/config.json`开局，不受菜单改写的`config.json`影响，见`Source/Test/README.md`。

## ReloadConfigFrom(path)

菜单"读取配置"用：`Config::ReadConfig(path)` 后若 dll_paths、resource_paths、story_scripts 全空，视为文件无效(ReadConfig 对打不开/语法错误只留空状态不报错)，恢复读回这个进程的配置文件(`GetConfigFilePath()`)并返回 false；否则套用与 `Initialize()` 相同的缺省目录回退(`ReadConfigWithFallbacks`，只对 dll_paths 回退，resource_paths 没配置就是没有)。只更新内存发现状态，不挂载不注册。
