# market.h / market.cpp

## 职责
股市：每个组织一支股票，总股数是`Organization::GetTotalShares()`（开局10000，缺钱增发会变多）。市民持股在`Organization::shareholders`里（股东+股数），没被市民持有的是组织自己的**库存股**。`Society`持有一个`Market`。

## 关键设计
- **价格**（`Price`）：`max(kMinPrice, 组织账户余额/总股数) × priceFactor`（四舍五入到分，再夹到`kMinPrice`）；倒闭的组织返回0（不能交易）。`priceFactor`初始1.0，没有上限；只有`kFactorFloor`(1e-3)的系数下限和一个`kMinPrice`(100分/股)的价格下限，保证不会变成0或负数。没有向1回落的机制，只有组织破产重启时`ResetQuote`把它复位成1.0。
- **挂单**：`Bid/Ask`只登记当天的买单卖单，不立即成交。买单按买家现金+存款能买得起的股数封顶，卖单按实际持股封顶。
- **撮合**（`Clear`，每天一次，在`Investor::Daily`之后）：每支股票用同一个成交价；成交量=min(总买量, 市民卖单+库存股)，买方按比例缩量，卖方先用市民卖单、不够再用库存股；每笔`Transfer(买方→卖方, STOCK_TRADE)`，卖方是库存股时付给组织账户，所以账本总和不变。价格系数看买单与全部供给（市民卖单+库存股）之差占总盘子的比例（`pressure=(买单−供给)/max(1,买单+供给)`，夹到[-1,1]），每天按`priceFactor *= 1 + 0.02×pressure`最多动2%，没有上下限（只有1e-3的系数下限）；买单没人接就涨，供给卖不掉就跌。
- **分红**：`Economy::Monthly`按持股数×每股可分配利润发红，库存股那份留在组织账户，并用`RecordDividend`记下每股分红，`AnnualYield`（分红×12/股价）给投资策略选股用。
- 离城和被移除的清算用`SellAllToTreasury`：持股按当前价卖回给组织，组织从自己账户付钱，股票变成它的库存股，之后有人挂买单时再卖出去。库存股那份分红留在组织账户。倒闭的组织股价是0，清算时拿不到钱。自然死亡不卖股票，直接过户给继承人，没有继承人就免费变回库存股(`populace/demography.md`)。
- 破产重启后`ResetQuote`复位行情。
- 状态：每支股票的`priceFactor`和`dividendPerShare`随社会段存档；挂单是当天的临时数据，不存档。

## 依赖关系
- 依赖：`Ledger`、`Organization`（持股、库存股）、`Citizen`。
- 被谁依赖：`Society`、`Economy`、`Investor`、`Emigration`。
