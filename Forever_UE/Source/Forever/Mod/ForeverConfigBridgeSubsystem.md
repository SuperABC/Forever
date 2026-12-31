# ForeverConfigBridgeSubsystem

## 职责

游戏启动配置界面(Story/Mod/Resource三screen)到`Config`静态方法的Blueprint桥接层(`UGameInstanceSubsystem`)。绝大部分方法是`FString`<->`std::string`的薄包装；业务逻辑只有依赖闭包计算、`ValidateAndStartGame`的聚合校验和配置存取三处。

## 关键设计

- **做成`UGameInstanceSubsystem`而不是Actor**：不用在Menu关卡里放置Actor，且`OpenLevel`不会销毁它(`ValidateAndStartGame`在`MountModContent()`和切关卡前后都要存活)，和`UForeverModSubsystem`同一套模式。
- **依赖闭包`ComputeRequiredModIds()`**：当前"必需启用"的mod id集合 = 全部Story screen脚本的`mod_dependences` ∪ 每个**已启用**mod id自己声明的`Config::GetModDependences`。脚本依赖改用 `Script::TryReadModDependences` 轻量读根节点（不构造里程碑、不进入脚本缓存）；读不到的脚本不锁定任何mod，原因逐条收集到 `lastModRowsError`，由 `GetModRowsError` 给Mod面板显示。key=被依赖的mod id，value=依赖方，去重。`GetModRows`据此填`bLocked`/`Dependents`。锁定判定不看concept，只认mod id。
- **消费依赖(2026-12-05)**：`GetModRows`另把每个已启用mod的`Config::GetModConsumptions`收成"被消费id -> 消费方"，填进`bConsumed`/`Consumers`(未勾选时行标黄)。不锁定，`StartGame`也不校验，见`Dependence/common/mod.md`"依赖的两种"。原来单独查一行的`IsModLocked`没人用，2026-11-29删掉。
- **`ValidateAndStartGame`**：先`Config::RescanFiles()`刷新资源目录里的`.layout`/`.script`文件列表、`Script::ClearCache()`清掉`.script`的解析缓存(改过的`mod_dependences`才会被校验看到)；再校验Story脚本依赖和每个已启用mod的依赖是否都在启用集合里(`Config::IsModIdEnabled`)，失败原因拼进`OutFailureMessage`，**失败时不改任何状态**；全部通过后调用`UForeverModSubsystem::MountModContent()`，任一mod的UE资产因蓝图接口版本不符被拒绝就把原因拼进`OutFailureMessage`并返回false，不写配置也不切关；挂载成功才`WriteConfig`写回`config.json`(只在这一刻保存，中途编辑不自动保存)，再经`UFadeSubsystem::OpenWorldLevel`先变黑再`OpenLevel(World)`(没有FadeSubsystem时直接`OpenLevel`)。
- **配置存取**：
  - `SaveConfigWithDialog`：弹保存对话框，把当前内存配置`WriteConfig`到所选json，不校验依赖，不动`config.json`。取消时返回false且error为空。
  - `LoadConfigWithDialog`：弹打开对话框，`UForeverModSubsystem::ReloadConfigFrom(所选文件)`，成功后立即`WriteConfig`覆盖`config.json`(写绝对路径，所选文件里的相对路径按它自己所在目录解析)。文件无效时配置恢复为`config.json`并返回error"配置文件无效或为空"。成功后调用方需刷新三个面板。
  - 游戏实际生效的配置是这个进程的配置文件`UForeverModSubsystem::GetConfigFilePath()`：默认`config.json`，命令行带了配置文件路径(`Forever.exe <config路径>`)时是那个文件(上面写回`config.json`的地方都写回它)。
- **`StartGameWithCommandLineConfig`**(2026-11-30)：用命令行配置文件直接开局，`AForeverMenuController::BeginPlay`调用。和`ValidateAndStartGame`共用私有的`StartGame(out, bWriteConfig)`，只是不写回配置文件(没编辑过，也不改动测试自带的config)。见`ForeverModSubsystem.md`"命令行配置文件"。
- `SelectFolder`/`SelectFile`：原生文件夹/文件选择器(`IDesktopPlatform`，父窗口见`ForeverDialogUtils`)；返回false表示用户取消，`OutPath`不变。
- 菜单按钮`SaveConfigButton`/`LoadConfigButton`是`BindWidgetOptional`，需在`WBP_ConfigMenu`里手工放置同名Button。

## 依赖关系

- 依赖：`Config`(`Source/Core/common/config.h`)、`Script::TryReadModDependences`、`UForeverModSubsystem`、`UFadeSubsystem`、`ForeverDialogUtils`。
- 被谁依赖：配置界面三个screen的Blueprint/Widget。

## 路网/取名必选校验
`ValidateAndStartGame`在依赖校验之后检查`Roadnets`/`Names`各自启用数恰好为1（0个或多个都加进失败信息），menu输出框显示并拦截开局。Mod行UI里已选中的单选项勾选框禁用，只能选别的切换（`UModCheckRowWidget`）。

## 主线剧情mod
`GetEnabledScriptMods()`/`GetMainStory()`/`SetMainStory(id)`：main_story只能是已启用的script mod。`ValidateAndStartGame`校验main_story非空且在script_mods里，否则在menu输出框报错。

`GetEnabledScriptMods`只返回当前dll提供的已启用script mod；`GetMainStory`在所选mod被取消启用或不在当前dll里时返回空，所以开局报错是“没有选择主线剧情mod”而不是“未启用”。

## Mod参数
`FModRow::Args`、`GetModArgs/SetModArgs(ConceptKey, ModId[, Args])`：包装`Config::GetModArgs/SetModArgs`。未启用的mod也能读写(暂存内存，不存盘，启用时带上)；`SetModArgs`会先去掉首尾空白。
