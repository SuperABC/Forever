# industry.h / industry.cpp

## 职责

`Industry`：工业系统域类，持有`Product`类型目录+`Storage`/`Manufacture`两张表，每天驱动
"工坊结算→全城物流→工坊开工"。**只管货物的生产、存放和流通，不涉及任何金额**：每笔货物流向
记在`GoodsFlow`流水里，由Society按流水付款收款（Step 3）。

## 关键设计

- **"工厂"叫"工坊"**：`XxxFactory`在本项目里是mod管理器，生产单位统一叫工坊（`Manufacture`）。
- **初始化**：`Init(components)`先按已启用的product mod建目录，再遍历Room：`Room::StorageType()`
  非空的生成一个Storage（名字=房间名），`Room::ManufactureTypes()`里每个manufacture mod id生成一个
  Manufacture（名字=`房间名#mod id`）。`GetStorageRoom()`/`GetManufactureRoom()`反查所属房间，
  Society据此找到付款的组织；工坊的两个cache也映射到工坊所在房间。
- **开局播种**：新开局`Init`之后调`SeedInitialStock()`，每个工坊的产出cache放半天产量（每个目标
  product：批数×批量÷2，取整）。读档不播种，库存完全以存档为准，见`industry.md`。
- **有序容器**：`products`/`storages`/`manufactures`都用`std::map`，物流先后顺序必须确定，同一份数据
  每次跑出同一个结果。
- **目录key=type**：`CreateProduct(modId)`创建后以`Product::GetType()`为key入目录，与`FindProduct(type)`
  同一个键，不要求mod的`GetId()`等于`GetType()`；两个mod声明同一type时后创建的被丢弃、返回先入表的那个。
- **Society每天同步进来的派生数据（不存档）**：`SetClosedRooms`（停业房间）、`SetStaffingRatios`
  （到岗率）、`SetExportKeepRatio`（出口阈值），都由`Economy::SyncIndustry`设置。
- `ApplyChange`是占位（Industry域目前没有Change子类），恒返回false。

## 每日流程：`Tick()`

跨天时：清空上一天的`flows`；A) 全体工坊`WorkAccount()`把上一轮产量结算进产出cache；
B) `Distribute()`物流；C) 全体工坊`StartProduce(产能比例×今天的波动系数)`按input cache存量和output cache剩余空间算今天产量。

**产能比例**=50%×(1+到岗率)，不设上限；到岗率=工坊所在房间开放岗位上的在岗人数/房间容量`WorkspaceCapacity()`（容量=满编），由`Economy::SyncIndustry`每天通过`SetStaffingRatios`同步(没登记的房间按到岗率1)。月结扩招会让岗位数超过容量（最多2倍），到岗率随之大于1，产能更高；缺员或裁员则低于1。比例大于1时原料需求和产出空间按比例放大，不够仍会压低。

**产能波动**（2026-12-15）：开工前每种工坊（同mod id）抽一个今天的系数，全部同类工坊共用，乘到产能比例上；期望1、封顶`ManufactureMod::outputFluctuation`倍的指数随机（`GetRandomExponential`，随机流`core.industry`），默认1=不波动。
同类共用是为了让全城供给真的有涨落：各厂各自随机会互相抵消，独立仓库就没有生意。系数不存档，影响已经在`pendingProduction`里。

## 物流：`Distribute()`

仓库按权限分三类：只能放（商店仓库、工坊input cache）=需求方；只能取（工坊output cache）=供给方；
可取可放=独立仓库（`Storage::IsDepot`，目前只有固体仓库的库房`storage_solid`，按`solid`标签收货，见`Source/Basic/industry/storage_solid.md`）。

拿货顺序（`Fulfil`，2026-12-15）：先工厂，工厂不够再独立仓库，再不够进口。同一级里各仓库按存量比例出货（`SplitByWeight`，最大余数取整；以前按名字顺序掏空第一家才轮到下一家，只有名字靠前的有生意）。
进口和独立仓库无关：直接从城外进到商店仓库或工坊原料仓，缺多少进多少。

1. **需求侧**：先精确product需求（`productDemand`，目标=比例×容量，缺口=目标-现有存量，且不超过剩余
   空间），再服务类型需求（`serviceTypeDemand`，该服务类型下所有product存量合计与目标的差额）。
   `Fulfil()`把内部可用供给按统一满足比例分给各需求方（先取整，余数按小数部分大到小补），
   没被满足的部分**直接进口**；服务类型需求缺口进口时买该类型下进口价最低的product。
2. **供给侧**（2026-12-15改）：
   - `StoreSurplus`：内销取完之后，工厂剩下的货**全部**存进独立仓库，不看留存比例，但每个仓库每种货不超过它的存储上限(见下)。各仓库按还能放多少的比例分；空间不够时各种货按数量比例缩减，取整剩下的再依次补满。
   - 独立仓库放不下了（满了、到了这种货的上限、或没有仓库收这种货）才谈得上出口：只出口超出留存阈值（`exportKeepRatio`，每天由`Economy::SyncIndustry`按`1−f`算出，f=0.5·e^(−0.5·(x−1))，x=当前全部外部注资/开局注资，x=1时是50%(公式见`Core/polit/policy.md`)）的部分，各货物按存量占比分摊，其余留在工厂。
   - 结算（`Settlement::SettleGoods`）：存进独立仓库按**出口价**，其余城内流转（工厂或独立仓库卖给商店/工坊）按批发价，所以独立仓库赚批发价和出口价的差。

货物按整份流转（`Whole()`取整，+eps避免浮点误差少算一份）。

## 独立仓库的存储上限（2026-12-15）

独立仓库的容量由它收得下的各种货共用。不设上限的话，长期过剩的那种货只进不出，几个月就占满仓库，别的货进不去、仓库没有生意（实测牛肉）。所以`GetDepotLimit`给每个仓库的每种货定上限：

- **上限 = 仓库容量 × 这种货上个月的城内消耗 ÷ 这个仓库收得下的所有货上个月的城内消耗**。上个月没有记录（开局第一个月）或这些货都没有消耗时均分。
- **消耗**=从工坊或独立仓库运进商店仓库和工坊原料仓的数量，**不含进口**（进口从城外直接进商店/工坊，不可能经过独立仓库，算进去会让城里缺的货多占额度）。这些仓库每天只补用掉的部分，所以等于消耗里由城内供应的那部分；开局第一次进满的量也算在第一个月里。`Record`里累计到`monthConsumption`。
- **跨月**(`RollMonth`，每月第一次`Tick`、物流之前)：上个月的消耗换成新依据，营业的独立仓库里超过新上限的货直接按出口价出口。停业的仓库不清，重新营业后等下一次跨月。
- 上限按仓库收得下的货种来分，所以**仓库的`categories`写得越细，收的货种越少，每种货能存的就越多**。
- `consumptionMonth`/`monthConsumption`/`lastMonthConsumption`是状态，追加在`world.industry`段末尾存档；旧存档没有，从当月重新累计、先均分。

## 停业房间
`SetClosedRooms`：企业倒闭时它占用的房间停业——这些房间的仓库不参与物流（`Distribute`跳过）、工坊不开工
（阶段C跳过`StartProduce`，但阶段A的`WorkAccount`照常结算上一轮已开工的批次）。

## 货物流水：`GoodsFlow`

`{from, to, product, quantity}`，`from==nullptr`=进口，`to==nullptr`=出口，否则是城内流转。
流水每次`Tick`重建，Society在同一天内读取。

## 依赖关系

- 依赖：`Product`/`Storage`/`Manufacture`、`Room`（Init时读StorageType/ManufactureTypes）。
- 被谁依赖：`AForeverFrameworkActor::EnsureIndustryGenerated`（Init）、Society（`Settlement`读流水按批发价
  付款收款，`Economy::SyncIndustry`同步派生数据）、`RequestImplement`（"product info"）、`IndustrySaveCodec`（友元）。
- 存档`IndustrySaveCodec`依赖：`Industry`/`Storage`/`Manufacture`（友元访问私有库存）、`Map`（取Component）。
- `IndustrySaveCodec`被谁依赖：`SaveGame::BuildArchive`，`AForeverFrameworkActor::EnsureIndustryGenerated`读档分支。

## 存档(IndustrySaveCodec)

工业域存档：`world.industry`段，保存所有会变化的状态——各product城内批发价、每个仓库库存、每个工坊
input/output cache库存和已开工未结算的`pendingProduction`，以及本月/上月的城内消耗(独立仓库的存储上限按它算)。

### 关键设计
- **结构不存档，状态存档**：有哪些Storage/Manufacture、容量、取放权限、需求都由Room和mod决定，读档时
  `Industry::Init(map.GetAllComponents())`重新生成，再按名字（房间名/`房间名#mod id`）放回库存。
  房间名是全局唯一的命名计数器，随地图存档恢复，所以名字稳定。
- **读档不播种**：开局的"产出cache放半天产量"只在新开局调`SeedInitialStock()`，读档完全以存档为准。
- 世界里已不存在的仓库/工坊（mod变了）的库存直接丢弃。
- 货物流水`flows`是当天`Tick`的派生结果，不存。
- 段是必须存在的，没有工业段的存档拒绝读取（所有存档段都是必须的）。
- 读档失败(含`Init`里抛异常)时新建的`Industry`由`unique_ptr`释放；工业段不写别的域，见`Core/common/save.md`"读档失败的回收"。
