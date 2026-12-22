# SceneElement.h / .cpp

## 职责

`ASceneElement`：场景里按距离加载/销毁的 Actor 的共同父类。现在的子类是门(`ADoorElement`)、红绿灯(`ATrafficLightElement`)、地上的物品(`AAssetElement`)；mod 自己的 Actor 蓝图想定显示距离也继承它。

它只有两个类默认值属性和一个读取函数：

- `loadDistance`(厘米，`EditAnywhere`+`BlueprintReadOnly`)：0=按这一类原来的规则；正数=近到这个距离就加载；负数=常驻(世界生成完就加载，不销毁)。
- `unloadDistance`(同上)：不大于加载距离(包括没填)时取加载距离的 1.15 倍。
- `GetRange(UClass*)`：返回 `FSceneElementRange{bCustom, bAlways, load, unload}`。不是本类的子类、或 `loadDistance`=0 时 `bCustom=false`。

## 关键设计

- **父类只存数值**：什么时候生成、销毁仍由各框架组件做(限量、空间索引、销毁前写回 Core 这些各类不一样)。距离怎么量也是各类自己的：

  | 子类 / 用法 | 谁在管 | 距离怎么量 | 默认值 |
  |---|---|---|---|
  | 门 | `ForeverDoorFrameworkComponent` | 玩家位置，高度差放大 | 跟"移动中市民"的流式距离；蓝图定的只认比默认大的，或常驻 |
  | 红绿灯 | `ForeverTrafficLightFrameworkComponent` | 玩家到路口中心，只算水平 | 构造函数里 16000/32000 |
  | 地上的物品(固定物品除外，仍按房间) | `ForeverAssetFrameworkComponent` | 玩家到物品，只算水平 | 构造函数里 4000/8000 |
  | 摆件(mod 的 Actor 蓝图) | `ForeverPropFrameworkComponent` | 相机到 Actor 原点的直线距离 | 组件的 200/230 米 |

- **读类默认值，不读实例**：生成之前就要知道范围，所以组件用 `GetRange(类)`。改某个实例的属性没有效果。红绿灯和物品读的是 C++ 类本身(距离写在构造函数里)，门和摆件读各自蓝图类的。
- **建筑装饰**：自己定了距离的装饰 Actor 不跟所在建筑的近处 LOD，改由摆件组件按它自己的距离摆(见 `BuildingElement.md`)。房间家具里的 Actor 不受影响，仍跟楼走。
- **没有纳入的**：路灯/房间灯(`ALampElement`)；载具和市民(父类必须是 `APawn`/`ACharacter`，不能再继承这个)。
- 只是新增了类和属性，蓝图接口版本(`FOREVER_BLUEPRINT_VERSION`)没有加。

## 依赖关系

- 依赖：引擎 `AActor`。
- 被谁依赖：`ADoorElement`、`ATrafficLightElement`、`AAssetElement`(子类)；`ForeverDoorFrameworkComponent`、`ForeverTrafficLightFrameworkComponent`、`ForeverAssetFrameworkComponent`、`ForeverPropFrameworkComponent`、`ABuildingElement`(读范围)；Sample mod 的摩天轮蓝图(`Forever_Mod/Sample/Cpp/Sample/building_ferris.md`)。
