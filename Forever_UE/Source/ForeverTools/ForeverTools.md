# ForeverTools(编辑器模块)

## 职责

只在编辑器里存在的资产制作工具，给无界面的 Python 脚本(`UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=...`)调用。UE 的 Python 接口做不了的事，用 C++ 包一层 `BlueprintCallable` 的静态函数暴露出去。不进发行包，游戏运行时不存在。

文件：`ForeverTools.Build.cs`、`ForeverTools.cpp`(模块入口)、`ForeverAssetTools.h/.cpp`(`UForeverAssetTools`：挂载内容目录、盒体物理资产)、`ForeverBlueprintTools.h/.cpp`(`UForeverBlueprintTools`：蓝图节点图)、`ForeverWidgetTools.h/.cpp`(`UForeverWidgetTools`：界面蓝图的控件树和控件事件)。在 `Forever.uproject`(`Type: Editor`)和 `ForeverEditor.Target.cs` 里登记。

这个模块只在主工程的编辑器里有(mod 的迷你工程和对外的 SDK 里都只有预编译的 `Forever` 模块)。要用它给 mod 做资产，就在主工程的编辑器里跑脚本，用下面的 `MountContent` 把 mod 的插件目录挂进来，生成的资产直接存进 mod。

## 关键设计

- **不依赖 `Forever` 模块，也不链接 Core/Dependence**：这里只做资产层面的事，不碰城市模拟内核。
- **Python 里的名字**：类 `unreal.ForeverAssetTools`，函数和属性是蛇形命名(`mount_content`、`build_box_physics_asset`、`unreal.ForeverBoxBody` 的 `bone`/`center`/`half_extent`/`follow_animation`)。
- **`MountContent(rootPath, contentDir)`**：把磁盘上的一个内容目录挂成内容根路径(`FPackageName::RegisterMountPoint`)并扫描资产。用途是**在主工程的编辑器里制作、保存 mod 插件里的资产**：主工程有全部 C++ 类(载具基类等)，mod 的迷你工程没有。例如 `("/Sample/", ".../Forever_Mod/Sample/UE/Sample/Plugins/Sample/Content")`，之后脚本里 `/Sample/...` 的资产可以正常加载和存盘，存到的就是插件目录。只在这次编辑器进程里有效。游戏运行时的挂载是 `UForeverModSubsystem::MountModContent` 做的，和这里无关。
- **`BuildBoxPhysicsAsset(mesh, assetPath, boxes)`**：给骨骼网格建一个只由盒体组成的物理资产并设成它的物理资产。Python 改不了物理资产的碰撞体列表(`SkeletalBodySetups` 没暴露)，所以放在这里。
  - 每条 `FForeverBoxBody` 一个盒子；一根骨骼只有一个 body，同一骨骼上的多个盒子都加进这个 body(只在第一次清空旧的；2026-12-18 修了每个盒子都把前面的清掉、只剩最后一个的 bug，船的重心因此落在船尾翻船、飞机只剩平尾碰撞)。盒子：`bone`、`center`/`halfExtent`(骨骼网格的组件空间，即参考姿势下的模型坐标，盒体的边和模型 xyz 轴对齐；函数内部换算到骨骼局部，骨骼在参考姿势下带旋转也对)、`bFollowAnimation`。
  - `bFollowAnimation=true` → `PhysType_Kinematic`：不参与模拟，每帧跟着骨骼的动画姿势走(炮塔、机械臂)；`false` → `PhysType_Default`：参与模拟(根骨上的车体)。
  - 碰撞体两两之间关掉碰撞(`DisableCollision`)：跟随动画的碰撞体否则会顶着参与模拟的车体乱跳。没有约束。
  - `assetPath` 已存在就原地清空重建，引用它的蓝图不受影响。物理资产和骨骼网格两个包都会存盘。失败返回空并打 `LogForeverTools` 的 Error。
  - 用到 `FPhysicsAssetUtils::CreateNewBody`(引擎的 `PhysicsUtilities` 模块)。
- **资产内部的对象**(`ListSubobjects`/`DumpSubobject`/`SetSubobjectProperty`，2026-12-10)：Niagara 系统里的发射器、模块、渲染器这类对象 Python 的接口够不着。这三个函数按"相对资产所在包的路径"(如 `NS_Exhaust:Fountain_1.NiagaraStatelessModule_InitializeParticle_0`)列出它们、读全部可编辑属性、改一个属性(值是属性的文本写法，结构体可以只写要改的成员)。改属性走 `PreEditChange`/`PostEditChangeProperty` 并标脏，存盘由调用方做。
  - 用途：**从引擎模板复制一份资产，再用脚本改参数**。坦克的排气烟和爆炸火球就是引擎的 `FountainLightweight`(轻量/无状态发射器)各复制一份，再改生成速率、寿命、粒子大小、颜色、速度、重力(`Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py` 的 `tune_niagara`)。
  - 轻量发射器的"分布"类属性里 `Min`/`Max`(运行时用)和 `ChannelConstantsAndRanges`(编辑器界面用)是两份数据，要写成一致的。普通发射器的参数在编译出来的脚本里，这三个函数改不到。
  - **这个工程场景曝光很高**(白天上万尼特)：引擎模板里亮度为 1 的粒子在画面里是又小又暗的点，几乎看不见。发光的特效颜色值要给到上万，烟这类暗的给几十。
- **`BuildTextureArray(assetPath, textures, maxSize)`**(2026-12-19，载具材质合并用)：用一组尺寸、格式相同的2D贴图建(或重建)贴图数组，第i层=第i张，压缩/sRGB/贴图组照第一张，`maxSize>0`限制烘焙尺寸。存盘。Python访问不到贴图数组工厂的`InitialTextures`。
- **`GenerateSkeletalLods(mesh, trianglePercents, screenSizes)`**(2026-12-19)：先删掉LOD1以上，再按每级的三角形比例和切换屏幕尺寸加LOD设置，调`USkeletalMeshEditorSubsystem::RegenerateLOD`自动减面。不存盘。Python改不了每级LOD的减面设置。依赖`SkeletalMeshEditor`模块。

## 蓝图节点图(`UForeverBlueprintTools`)

UE 自带的 Python 接口能建蓝图、改类默认值，但**不能往事件图里加节点和连线**。mod 的载具/炮弹这类蓝图要有逻辑(重写操控事件、命中后执行 Change)，又要求能用脚本重复生成，所以包了这一层。Python 里是 `unreal.ForeverBlueprintTools`，函数蛇形命名。

- **用法约定**：节点用字符串 id 指代(`add_xxx` 的返回值，是节点的 Guid；失败返回空串并打 `LogForeverBlueprintTools` 的 Error)。引脚用名字指代：函数调用节点的引脚名=C++ 参数名，执行引脚 `execute`/`then`，返回值 `ReturnValue`，目标对象 `self`；分支是 `Condition`/`then`/`else`；顺序是 `then_0`、`then_1`……；变量读/写节点的引脚名=变量名。拿不准就 `get_pins(bp, node)`。
- **函数**：

  | 函数 | 作用 |
  | --- | --- |
  | `get_or_create_blueprint(asset_path, parent_class)` | 取已有的或新建。已有蓝图父类不一致时返回空(不改父类) |
  | `add_component(bp, class, name, attach_parent, socket)` | 加组件(同名复用)，返回模板对象，用 `set_editor_property` 改属性。`attach_parent` 可以是本蓝图的组件，也可以是父类 C++ 里的组件(如 `CarMesh`)；`socket` 是插槽或骨骼名。`attach_parent` 为空且蓝图的根还是自带的占位 `DefaultSceneRoot` 时，新加的场景组件**顶替它当根组件**(弹射物要求根组件就是碰撞体) |
  | `get_inherited_component(bp, name)` | 父类 C++ 组件在本蓝图里的模板(改骨骼网格、轮子设置等) |
  | `add_variable(bp, name, type, default)` | 成员变量。类型 `bool/int/float/name/string/vector/rotator`，加 `[]` 是数组；默认值是引脚文本写法(`"1.5"`、`"true"`、`"1.0,2.0,3.0"`、数组 `"(0,2,4)"`) |
  | `set_node_property(bp, node_class_name, property_name, value)` | 改蓝图(含动画蓝图)所有图里某类节点的属性，值是属性的文本形式；动画节点的属性在它的 `Node` 结构里，先在节点上找、找不到再到 `Node` 里找。返回改了几个节点，改完调 `compile_and_save`。例：`Tools/Internal/set_foot_ik_lod.py` 把 `AnimGraphNode_ControlRig` 的 `LODThreshold` 设成 0 |
  | `clear_event_graph(bp)` | 删掉事件图全部节点(重新生成前调) |
  | `add_event(bp, function_name)` | 重写父类事件：`BlueprintNativeEvent`/`BlueprintImplementableEvent` 的函数名，如 `ControlDrive`、`ReceiveTick`、`ReceiveBeginPlay`、`ReceiveHit` |
  | `add_call(bp, owner_class, function_name)` | 函数调用节点(成员或静态函数)。`self` 不连=对蓝图自己调用 |
  | `add_variable_get / add_variable_set(bp, name)` | 读/写成员变量、本蓝图的组件、父类里蓝图可见的属性 |
  | `add_property_get / add_property_set(bp, owner_class, name)` | 读/写**别的对象**的属性(比如某个组件的属性：弹簧臂的 `TargetArmLength`，引擎没给它设置函数)。目标对象连到 `self` 引脚，值引脚名=属性名 |
  | `add_branch(bp)`、`add_sequence(bp, outputs)` | 分支、顺序 |
  | `add_for_each_loop(bp)` | 数组遍历(引擎 StandardMacros 的 ForEachLoop 宏，2026-12-11 加，武器 HUD 遍历角色挂着的 Actor 用)。引脚以引擎宏为准：输入执行和 `Array`，输出 `LoopBody`、`Array Element`、`Array Index`、`Completed`，不确定时用 `get_pins` 看 |
  | `connect(bp, from_node, from_pin, to_node, to_pin)` | 连线。能自动转换的类型(如 bool→float)引擎会自动插转换节点；连不上返回 False |
  | `set_pin_default(bp, node, pin, value)` | 输入引脚默认值；对象/类引脚写资产路径 |
  | `get_pins(bp, node)`、`dump_event_graph(bp)` | 列引脚、把整张图导成文本(核对用) |
  | `compile_and_save(bp)` | 编译并存盘，返回错误/警告文本(空串=没问题)。有 Error 时不存盘 |

- **只支持事件图**，节点种类就是上表这些：宏只有 `ForEachLoop` 一个，没有时间轴、自定义函数图、自定义事件。需要循环的逻辑做成主程序里的 `BlueprintCallable` 批量接口(例如 `AVehicleElement::DriveWheelsAtSpeed` 收一个轮子下标数组)。
- **节点位置**按创建顺序排成 6 列网格，能看但不好看。生成的蓝图之后可以在编辑器里正常打开修改；重新跑生成脚本(`clear_event_graph` 后重建)会覆盖手改的图。
- **节点标题随编辑器语言变**(`dump_event_graph` 在中文环境下事件/分支是中文)，脚本里核对导出文本时只比对函数名、默认值和连线。
- **引擎自带函数的节点标题是本地化的**(中文编辑器里 `IgnoreActorWhenMoving` 显示成"移动时忽略actor")，主程序自己的函数显示原名。
- **实例**：`make_tank_blueprints.py` 里的 `Graph` 类是在这些函数上包的一层(值写成 `(节点, 引脚)` 就是连线，否则是默认值)，坦克蓝图 240 个节点全是它生成的，照着写新蓝图最快。
- **自检**：`Forever_Mod/Sample/UE/Sample/Scripts/check_blueprint_tools.py` 在迷你工程里生成一个父类是 `AVehicleElement` 的蓝图，把每种节点用一遍并核对结果，改了这个工具之后在主工程的编辑器里跑它。

- **`ReplaceInPinDefaults(blueprint, from, to)`**(2026-12-19)：把蓝图所有图里输入引脚默认值文本中的`from`换成`to`，返回改了几个引脚，不编译不存盘。
  挂载路径改名(比如 Test mod 改名 Sample，`/Test/`→`/Sample/`)后，写在节点文本里的资产路径(`ApplyChange`的`change`参数)引擎不会跟着改，用它修。脚本见`Tools/Internal/replace_blueprint_text.py`。

## 界面蓝图(`UForeverWidgetTools`，2026-12-10)

界面蓝图(Widget Blueprint)比普通蓝图多一棵控件树，UE 自带的 Python 接口建不了它、也加不了控件。这里只包界面蓝图特有的三件事，事件图里的节点(`Tick`、函数调用、读控件变量……)仍然用上一节的 `UForeverBlueprintTools`——界面蓝图也是蓝图，两边用同一个对象。

| 函数 | 作用 |
| --- | --- |
| `get_or_create_widget_blueprint(asset_path, parent_class)` | 取已有的或新建。父类要是 `UUserWidget` 的子类(mod 的界面用主程序的 `ModWidget`)。已有的父类不一致、或那个路径上不是界面蓝图：返回空 |
| `clear_widgets(bp)` | 删掉控件树里的全部控件(重新生成前调) |
| `add_widget(bp, widget_class, name, parent_name)` | 加一个控件，返回模板对象：用 `set_editor_property` 改属性，用它的 `slot` 改布局(画布面板里是 `CanvasPanelSlot`：`set_anchors`/`set_alignment`/`set_position`/`set_size`/`set_auto_size`)。`parent_name` 是能放子控件的控件名(`CanvasPanel`、`Overlay`、`Button`……)，`'None'` = 当根控件 |
| `add_widget_event(bp, widget_name, event_name)` | 控件事件节点，`event_name` 是控件上多播委托属性的名字(按钮的 `OnClicked`)。返回节点 id，执行输出是 `then`。要在控件都加完之后调 |

- 加出来的控件都是变量：事件图里 `add_variable_get(bp, 控件名)` 读到它(比如把文本控件连到 `SetText` 的 `self`)。
- 界面蓝图的事件名和 Actor 不一样：每帧是 `Tick`(引脚 `MyGeometry`、`InDeltaTime`)，创建时是 `Construct`。
- 顺序：建蓝图 → `clear_widgets` → 加控件、设属性 → 改类默认值 → `clear_event_graph`、加节点 → `compile_and_save`。
- 只做了这次用到的：没有动画、属性绑定、命名插槽。控件的外观(字体、颜色、画刷)靠 `set_editor_property` 一项项设，做不出复杂的样式；要好看就在编辑器里手工做，或者生成后手工改(重新跑生成脚本会覆盖)。
- **实例**：`make_tank_blueprints.py` 的 `make_widgets`(HUD、准星)。按钮事件(`add_widget_event`)开发时用测试面板验证过，面板已删，现在没有实例。

## 依赖关系

- 依赖：引擎的 `UMG`、`UMGEditor`(界面蓝图)、`UnrealEd`、`AssetRegistry`、`PhysicsCore`、`PhysicsUtilities`、`BlueprintGraph`、`KismetCompiler`。
- 被谁依赖：`Forever_Mod/Sample/UE/Sample/Scripts/make_tank_physics.py`(坦克的三盒体物理资产)、`make_tank_blueprints.py`(坦克的全部蓝图和特效)、`check_blueprint_tools.py`(节点图工具自检)。
