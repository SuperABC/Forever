# settlement.h / settlement.cpp

## 职责
把钱和Industry的货物流水对上。Industry只记录"谁给谁多少货"（`GoodsFlow`），付款收款全部在这里：
`InitFunds`新开局注资，`SettleGoods`按流水结算货款。

## 关键设计
- **注资**：城市外账户给每个**成年**市民`N(1万元, 3000元)`(未成年人不给：他们没有花钱的地方，成年搬出时由家里的成年人给一笔，见`populace/demography.md`，2026-12-12起)（截断到不小于0），给每个组织其mod的`initialFunds`。
- **货款**（每笔流水 = 数量 × 单价）：
  - 城内流转：买方付给卖方，单价=批发价（初始=进出口价平均值）；
  - 进口：买方付给城市外，单价=进口价；进口价**已含关税**：`tariffPercent`（25%）是对不含税价的税率，对应含税进口价的25/125=20%。买方总共只付进口价，其中20%当场付给政府，其余付给城市外；
  - 出口：城市外付给卖方，单价=出口价，**没有关税**。
- **买卖双方是谁**：流水里的Storage经`Industry::GetStorageRoom`得到房间，再由`Society::OwnerOf(room)`
  得到占用该房间的组织；没有组织占用的房间归政府。工坊cache所在房间就是工坊房间。
- 货款不检查买方余额：余额为负就是企业倒闭，由Society判断。
- 结算只动账本，总和不变；每日调用后应校验`Ledger::Total()==0`。

## 房租（Step 4）
`PayRents`日结：每个`Rent()>0`的房间，使用者付给房东——房东是房间owner（私有）或政府（公有/无主）。
住宅由里面的户付：多户合住时房租按户数均分（余数分依次多给前几户，总额不变），每户再由成年成员按各自财富等比例分摊(`Society::SplitByWealth`，同服务付款，2026-12-12起，之前均摊)；
剧情角色的户(`Household::HasStoryMember`)不付房租也不占份额：只住着剧情角色的房子不收租，合住的普通住户照旧付全额。
没人住的住宅不收租。工坊、商店等由占用该房间的组织付；没有组织经营的空置房间不收租(2026-12-09：原来`OwnerOf`找不到组织时返回政府，变成政府替空置商铺/办公室/摊位给私人房东付租)，倒闭的组织也不付。房东（非政府）当场按`rentTaxPercent`（20%）把房租收入的一部分交给政府（税收一律即时缴纳）。

## 依赖关系
- 依赖：`Society`（账本、政策、`OwnerOf`）、`Industry`（流水、价格目录）。
- 被谁依赖：每日经济驱动（`Economy::Daily`，由`WorldStep`调用）。

## `InitFunds`
`InitFunds(society, citizen, amountCents=-1, resetBaseline=true)`：给一个市民建钱包并注入初始资金(`Outside→citizen, INJECTION`，默认计入`initialInjection`基准；迁入人口传`resetBaseline=false`，基准保持开局值)，缺省金额取N(1万元, 3000元)(2026-12-12从N(5000元, 2000元)调高)。spawn_npc出来的每个市民都调用，不管是否接入经济系统，这样之后被玩家操控时直接有钱可用。
