# ModAssetSubsystem.h / ModAssetSubsystem.cpp

## 职责

mod 和脚本填的 UE 资产路径统一从这里加载(2026-12-20，之前各组件各写一份)。对 mod 作者的规则写在 `Source/Dependence/common/mod.md`"资产路径规则"，这里是实现。

- `Load(assetPath, animPath)` → `FModAsset`：自由摆放的，三种类型(`EModAssetKind`：静态网格、骨骼网格、Actor)按加载出来的实际类型认。怎么摆见 `Element/ModProp.md`。
- `LoadStaticMesh(path)`：重复铺、拉伸的，只认静态网格。
- `LoadClassOf(path, 父类)`：路灯、门、载具、特效，必须继承指定的类。
- `GetLocalBounds(asset)`：模型在自己坐标系里的包围盒。

## 关键设计

- **每局一份**(`UWorldSubsystem`，同 `UStreamFadeMaterials`)：加载到的资产由它的 `UPROPERTY` 表持有，一局期间不会被回收，换局自动放掉。所以 `FModAsset` 可以随便拷贝、存在不是 `UPROPERTY` 的地方。
- **路径写法**：先按"包路径.名字"加载，再试加 `_C`。编辑器里蓝图按"包路径.名字"加载到的是 `UBlueprint`，取它的生成类；打包后没有 `UBlueprint`，落到 `_C` 上，所以两边写法一样。
- **成功失败都缓存**，键是"assetPath|animPath"；警告按整条文字去重，同一个错误只报一次。`who` 是用途，写进警告里。
- **动画**：序列进 `animation`、动画蓝图类进 `animClass`，最多一个非空；填在静态网格或 Actor 上忽略并报一次警告。
- **Actor 的包围盒**：临时生成一个只构造组件(`ExecuteConstruction`)、不走 `FinishSpawning` 的 Actor 来量，不会触发蓝图的 `BeginPlay`，量完销毁，每个类只量一次。没有任何带包围盒的组件时按 1 米的方块算。

## 依赖关系

- 依赖：引擎资产加载。
- 被谁依赖：`ModProp`、`Element/{AssetElement,BuildingElement,VehicleElement,DoorElement}`，`Framework/` 下按 mod 路径加载资产的各组件，`Player/{ForeverThrowableComponent,ForeverWeaponVisualComponent,ForeverExplosionEffect}`。材质、贴图、声音、界面类不走这里。
