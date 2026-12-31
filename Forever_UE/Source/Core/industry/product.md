# product.h / product.cpp

## 职责

`Product`：一种产品的**类型目录条目**，独占持有一个`ProductMod*`——和`Vehicle`
持有`VehicleMod`同一个模式（见`traffic/vehicle.h/.md`），构造函数传入
`ProductFactory*`+id，内部调`factory->CreateProduct(id)`拿到`ProductMod*`，
析构时`factory->DestroyProduct(mod)`。**`Product`由`Industry`创建、持有一份，作为全局目录**
（`std::map<string, Product*>`，key=`Product::GetType()`，和`Industry::FindProduct(type)`的查询键一致；
不要求mod id等于type，同一个type只保留先创建的那个，见`industry.md`）。

`Product`只存配方/分类/价格定义，不存任何库存数量（唯一可写、进存档的状态是`wholesalePrice`）——"当前存了多少"这类库存数据
全部放在`Storage`自己的存量表里（见`storage.md`）。一种产品在全城只需要一份
`Product`实例（Industry的目录），不需要每个仓库各自创建一份`Product`对象来
存量。

## 关键设计

### 批次配方：`batchSize`/`ingredients`/`byproducts`

配方直接内嵌在`Product`本身，不是独立的Recipe类，是**批次配方**：

- `batchSize`（对应产品设计里的"x"）：一批产多少份（`float`，可为小数；`<=0`的配方工坊跳过）。
- `ingredients`：`unordered_map<type, 数量>`，生产**一批**（即`batchSize`份）
  需要多少某种原料。
- `byproducts`：同上，生产一批会额外产生多少某种副产品。

工坊mod的`targets`（见`manufacture_mod.h`）是product type→每天目标批数（整数）。`Manufacture`
按副产物覆盖抵消后的净目标批数开工，当天的实际产量按整数批次结算：候选批数`floor`后还要按
原料和产出仓剩余空间回退到可行，数量=`批数×batchSize`。`batchSize`是`float`（可为小数），
批次数必须是整数；具体的批次展开/抵消算法见`manufacture.md`。

### 价格

全部是`int64`、单位分。mod给出零售价/进口价/出口价，要求`零售价>进口价>出口价>0`，不满足整个product判无效
（构造函数里销毁mod并置空，`IsValid()`为false）。城内批发价`wholesalePrice`不是mod字段，初始=
(进口价+出口价)/2，进存档（`industry.md`）。预留了`SetWholesalePrice`给市场调控用，但现在除了读档没有地方调它，所以批发价一直是这个初始值。
`Settlement::SettleGoods`按流向取价：进口用进口价，出口用出口价；城内流向存进独立仓库(`flow.to->IsDepot()`)时按出口价，其余城内流向按批发价。
零售价是商店卖给市民的单价（商店商品列表/玩家购物按它计价，`ShopOrganization`也把它作为服务单价报给`Economy::RunServices`）。

### 服务类型：`serviceType`/`serviceQuality`

市民可直接消费的产品带服务类型（如food）和质量；`serviceType`为空表示暂不开放市民直接购买（小麦/牛肉等原料）。
`Storage`的服务类型需求按它匹配。

### 分类标签：`categories`

`categories`是一个字符串数组，不是专门的Category类——`Storage::AcceptsCategory`把它和仓库的
`categories`比较，只要有任一字符串相等就算匹配；`Product`自己不做比较逻辑。
Core只在`Industry::GetDepotLimit`里用它判断某个产品是否属于这个独立仓库(`Storage::IsDepot`，
可取可放)的经营范围，从而算这种货在仓库的存储上限（`RollMonth`超限吐货、`StoreSurplus`
往独立仓库存货都经过它）。工坊内部cache的`categories`为空，靠取放权限和精确的product需求驱动；
普通仓库的补货由storage mod的`productDemand`/`serviceTypeDemand`决定，都不走分类匹配。

### 创建失败：`IsValid()`

`Product`构造函数不保证`mod`非空——`id`对应的产品没有被注册，或者注册了但没有
在`config.json`的`"product_mods"`数组里启用，`CreateProduct`都会返回
`nullptr`；价格关系不合法同样判无效。`Product::IsValid()`供`Industry::CreateProduct()`创建完之后立刻
检查，失败就整个丢弃这个`Product`，不会把半成品塞进目录。

## 依赖关系

- 依赖：`Dependence/industry/product_mod.h`/`product_factory.h`（`ProductMod`/
  `ProductFactory`）。
- 被谁依赖：`Industry`（持有所有权，`CreateProduct`，按type查目录）、`Society`的`Settlement`
  （按流向读进口价/出口价/批发价）、`Economy`（商店列表/玩家购物读零售价）、`Manufacture`（配方展开算法要反复查`Product`的
  `ingredients`/`byproducts`/`batchSize`，见`manufacture.md`）。
