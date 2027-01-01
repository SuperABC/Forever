# economy.h / economy.cpp

## 职责
每日经济驱动链：`Economy::Daily`把Industry当天的货物流水、市民的服务需求、组织的服务供给、工资房租补助和月结税收串成一条线。

## 税收一律即时缴纳
每笔交易发生时当场缴税，没有"当月累计、月末统一缴"的环节：
- 关税：进口价已含关税，25%的税率对应进口价的20%。买方付进口价，其中20%当场付给政府，其余付给城市外（出口无关税）；
- 消费税：商店每笔销售当场把销售额的10%交给政府；
- 房租税：房东（非政府）收到房租时当场把20%交给政府；
- 所得税：发工资时当场代扣20%，股东拿到分红、市民收到存款/国债利息时当场缴20%；
- 企业税：不对应单笔交易，按"利润实现时缴"处理——月度分红时对可分配利润先缴25%，再分红。

## 倒闭与重启（`UpdateBankruptcies`，在跨月的`Monthly`之后、`MatchUnemployed`和`SyncIndustry`之前）
- **倒闭**：企业账户为负就倒闭（`Organization::IsBankrupt`，随社会段存档）。倒闭企业：员工**全部裁掉**（`Organization::LayOffAll`，所有岗位关闭，员工变失业者领失业补助、可去别家求职）、不发工资、不提供服务、不付房租、不参与月度分红和`MonthlySettle`；重启时`ReopenInitial`让mod重新设计满编岗位计划，空缺由每天的`Society::MatchUnemployed`补上；占用的房间通过`Economy::SyncIndustry`同步给Industry，仓库不再参与物流、工坊不再开工。`SyncIndustry`同时把各工位房间的到岗率(开放岗位上的在岗人数/房间容量，扩招超编时大于1)同步给Industry，工坊产能比例=50%×(1+到岗率)。
- **重启**：之后每天查询。没有mod或`shareholders`为空的倒闭企业不尝试。先按mod的`RestartChance(同类型营业家数, 同类型倒闭家数)`掷一次骰(夹到[0,1]，基类默认0.1)，掷不中今天就不试。掷中了再对mod声明的**每个股东位**找一位可动用资金(现金+存款，`Society::SpendableOf`)超过"初始资金×占股比例"的市民（在城、参与模拟、年龄不低于Core固定成年年龄`kAdultAge`；同一人只担一个股东位）；每个位置都找到才重启：旧负债核销（由城市外账户承担），选中的市民按占股比例集资凑齐初始资金，新的股东按`Organization::SplitShares`换算成股数、替换旧的（旧股东的股份作废、总股数复位到`kTotalShares`、库存股清零），股市行情复位，重新营业。只要有一个位置找不到就继续倒闭。
- 因为要求"可动用资金超过初始资金×占股比例"（多数商店/工厂是2万元/位，各组织mod的初始资金和股东位不同），而普通市民只有五千元左右，重启在经济初期很难发生，要等有人靠房租和分红富起来。

## 每日顺序（`Daily`）
0. **跨月先做月度分红**：当前月份（年*12+月）与`Society::lastMonthKey`（存档状态）不同就先执行`Monthly`，再开始今天。
0. **倒闭与重启**（见上），随后`Society::MatchUnemployed`让失业者补上开放的空缺，再同步停业房间和到岗率。
1. **货款日结**（`Settlement::SettleGoods`）：按Industry当天的货物流水付款（含进口关税）。Industry必须已经Tick过。
2. **服务**（`RunServices`）：
   1. 把各组织（有script的）仓库里的货物写进`script`的`self.stock.<货物类型>`（整数库存）；
   2. 收集全城组织的服务：组织mod的`CollectServices`在自己的`services`里填(服务名,类型,单价,质量,capacity)；
   3. 市民的需求(2026-12-11起由service mod声明，见`service.md`)：供给按大类(`ServiceOffer::type`)归类，"质量->当日最低单价"档位表按大类各建一张。
      每户、每个大类：**今天这个大类有供给者**时，户里每个未被操控的活跃市民先涨当天的`DailyDemand(本人财富, 年龄)`×个人系数×全城系数(2026-12-15，`ServiceMod`的两个波动幅度，个人系数每人每天抽、全城系数每种服务每天抽一次，随机流`core.service`)(不超过上限`max(PercentToDemand(0, daily),1)`，上限按不波动的算；`daily=0`仍为0，2026-12-26起避免上限不足1份永远买不到)，
      再按需求值的整数部分买；没有供给者的大类不涨(没有理发店就没有理发需求)。玩家(`protectedCitizen`)不涨也不在这里买。
      选档：单位预算=`Budget(整户财富)`÷整户今天这个大类要买的总份数(整户财富=全体成员的余额+存款+国债本金，2026-12-12起，之前只看活期余额；`Budget`用这个市民所属的service)，在单价<=单位预算的各档里随机选一档，权重=质量的平方(`kTierPreference`，2026-12-15，之前总是取最高档：便宜的超市、路边摊几乎没人去。每人每次单独抽，随机流`core.service`；只有一档买得起就不抽)，一档都够不着取最低档；选好之后问这个市民的scheduler要不要改(`Scheduler::SelectService`，2026-12-16，可以选买不起的档)(账户允许为负)；该档就是这条需求愿意接受的最高质量；
   4. 供给按质量分组，从最高质量组往低**逐组填充**：一组只服务所选档>=该组质量的需求(高质量剩余不会去服务低档，不提供超过预算的服务)，需求按所选档从高到低领取；选的档和更低的档都卖完了的，第二轮放宽到买得起的最高档再分一次(2026-12-15)；组内多家提供者按`capacity`比例分，余数按小数部分补；
   5. 各条需求依次从本组配额里买：所在户的成年成员按各自财富(余额+存款+国债，同选档预算的口径，负数按0，全都<=0时均摊)等比例付款(`Society::SplitByWealth`，2026-12-12起，之前均摊：预算按整户财富选档、却按人头均摊，较穷的一方被扣成负数)(没有成年人时全体成员分摊)，价格是提供者自己的`unitPrice`。**市民账户允许为负**(先现金后存款，都不够才变负，见`treasury.md`"付款口径")；买到几份需求值就减几份，没买到的计入`unmet`但**留在需求值里**下次再买；`ServiceStat::soldByQuality`记各质量档卖出份数；
   6. **服务出口**(2026-12-11)：组织mod开了`exportServices`的，每条报价在卖给市内之后再卖`floor(产能×ln(2−x)×f)`份到城外，f=`ExportFactor(注资比)`=0.5·e^(−0.5·(注资比−1))(2026-12-12从1/(1+注资比)换成指数，见`Core/polit/policy.md`"三重负反馈")，x=当天卖给市内的份数/产能(卖光不出口；ln(2−x)≤1−x，不会超过剩下的产能)，
      f是和商品出口同一个总量负反馈(城里钱越多出口越少；商品那边是`SyncIndustry`里的出口阈值1−f)；单价=市内单价(2026-12-12从一半改成相等：份数已经被公式限制，不在单价上再打折)，城市外付给组织(`Flow::SERVICE_EXPORT`)，不缴消费税。`ServiceStat::exported/exportRevenue`记份数和收入。公式和价格比例写死在Core，不做成mod可定制；
   7. 组织mod的`ApplyServiceUsage`只改script变量（扣`self.stock.*`，用掉的份数=卖给市内的+出口的），系统按变量值回写Storage库存，mod不碰Core对象；商店当场缴消费税(只对卖给市内的)。
3. **房租日结**（`Settlement::PayRents`，含房租税）。
4. **工资日结**：每个有人上岗的岗位，组织付`mod->wage`给员工，当场代扣所得税。
5. **补助日结**：政府付给未成年人（<18）未成年补助（发给所在户的成年人均摊）、18岁到60岁无工作者失业补助、满60岁养老金，补助不征税。基数默认50/80/100元，可由党派调整，实际额=基数×补助系数，见`Core/polit/policy.md`。
6. **金融**（见下"金融与政府融资"）：天序号+1，到期国债还本，`Investor::Daily`市民存取款/挂股票单，`Market::Clear`撮合，最后`FundGovernment`补政府缺口。

## 月度结算（`Monthly`）
0. **月度结算与岗位调整**（每个非倒闭企业，在企业税/分红之前）：当月利润=月结时余额−`lastSettledBalance`（上次月结完成后的余额，开局用初始资金）；填`OrganizationMonthlyState`调`mod->MonthlySettle`，mod就地改岗位计划`vacancies`/分红率/增发股数；`vacancies`非空的mod由`Organization::ReconcileJobs`对账——计划多了就重开已关闭的Job、不够再新建，少了就先关空缺岗位、再随机裁在岗的（被裁者`SetJob(nullptr)`变失业）。Job只增不删（存档下标和脚本键`job:i:k`依赖顺序），关闭用`closed`标记。企业税和分红的基数改为`min(当月利润, 余额−初始资金)`，留存利润不会下月重复征税/分红。
   裁员不裁不参与模拟的人(`hire_npc`安排的剧情角色)：只剩他们时少裁几个，多出来的岗位留着(2026-12-22)。
1. **增发**（`IssueShares`，分红之后、结息之前）：只处理`mod->issueShares>0`的企业（缺钱触发的规则在mod里，Basic是账户为正但低于初始资金30%时增发总股数的20%），总股本最多到初始发行量的4倍。新股先进库存股，老股东按持股比例按当前股价优先配售（受现金+存款扣除备用金限制），付款进企业账户（`STOCK_TRADE`），认不完的留在库存股等市场买。
1. **分红**：可分配利润=`min(当月利润, 账户余额−initialFunds)`，先对这笔钱缴企业税，税后按mod的`dividendPayoutRatio`取一部分、按**持股数**分给股东（每股分红=税后要分的钱/总股数；库存股那份和整除的零头留在企业），股东当场缴所得税。可分配利润<=0或没有股东不分红。每股分红记进`Market`供选股用。
2. **结息**：`Treasury::PayInterest`，政府付存款和国债利息，市民当场缴所得税。
3. **离城检查**：`Emigration::Monthly`，一户里所有在场成年人净资产都为负就整户离开，见`emigration.md`。离城市民放进当天`DailyReport::departed`，`MonthlyReport`记户数和人数。

## 金融与政府融资
- **股市**：每个组织开局1万股，增发会抬高总股数；股价=账户余额/总股数×浮动系数，每天按同一成交价撮合买卖单，见`market.md`。市民的存款、买卖股票、认购国债按风险偏好决定，见`investor.md`。
- **存款**：政府当银行，市民存款转进政府账户并记负债，政府按年利率（`depositRateBp`，默认3%）每月付息，见`treasury.md`。
- **政府净头寸** = 政府账户 − 存款 − 国债本金。税率/补助的负反馈用净头寸（`Society::GovernmentNetRatio`），所以借来的钱（国债、存款）抬高账户的同时抬高负债，不改善指标；印钞没有负债，直接改善。
- **补缺口**（`FundGovernment`，每日最后）：政府账户为负时，先向市民发国债，利率=存款利率+`bondPremiumBp`（默认再加3%），期限`bondTermDays`；国债补不满的剩余缺口（认购后按政府账户重新算，用存款认购的部分政府没有进账）由城市外账户直接印钞打给政府（`Flow::PRINT_MONEY`，城市外账户更负、政府账户变正，总和仍为0）。到期国债本金也从政府账户还，不够时当天重新发债/印钞。

## 关键设计
- 全部金额int64分，资金只经`Ledger::Transfer`流动，总和恒为0。
- 需求类型、每天涨多少、预算怎么定都由service mod声明(2026-12-11)，Core只按大类撮合，不认识任何具体服务。
- 员工不会因为企业亏损离职。
- 每日顺序里 `UpdateBankruptcies` 与 `SyncIndustry` 在货款结算之前，Industry 必须已经 `Tick`。
- `SyncIndustry`每个世界步(`WorldStep::Step`)都调，但停业房间和到岗率只在输入变过时才重算(2026-12-19)：`Job::SetOccupant/SetClosed`、`Job`/`Organization`的构造析构、`Organization::SetBankrupt`调`MarkIndustryInputsChanged`递增一个全局版本号，`Industry`记着上次按哪个版本算的。结果和每步都算完全一样；负反馈系数只读账本，每次照算。以后新增会改变"哪些房间停业/岗位开不开/谁在岗"的写法，必须也调`MarkIndustryInputsChanged`。

## 依赖关系
- 依赖：`Society`（账本、月份状态、政策、Treasury、Market）、`Industry`（库存）、`Settlement`、`Investor`、`Emigration`、组织mod接口。
- 被谁依赖：`WorldStep`(UE的`AForeverFrameworkActor::StepWorld`和CoreTest共用的每日结算入口)。

## 玩家参与经济（`PayWage` / `ListShopItems` / `PlayerPurchaseCart`）
玩家的钱就是当前被操控市民自己的钱：现金(`Ledger`账户)+存款，不另设玩家钱包。暂停界面把现金、存款、国债、股票分开显示。
- `PayWage(society, org, worker, amount)`：由岗位所属组织给市民发一笔工资(`Flow::WAGE`)，代扣所得税，同`PayWages`的口径。玩家操控的市民去不去上班不影响每日工资结算，所以玩家手动打工是**额外一份**工资。
- `ListShopItems(industry, player, organization)`：商店商品列表。组织占用的Component里所有房间对应的仓库库存按productType汇总(向下取整，>=1)，价格取Product零售价，`Player::FindAssetTypeByProduct`找不到对应Asset的不列出，按productType字典序。
- `PlayerPurchaseCart(society, industry, player, seller, buyer, cart)`：按购物车(productType→数量)买。要求不超库存、总价不超过buyer的现金+存款(`Society::SpendableOf`)、`Player::PlanCarry`可行，否则返回NoMoney/NoSpace/Invalid且不改任何状态；成功后按方案把每件(count=1)放进容器(`AddContent`)或手上(`AddByPath`)，只对实际放下的件数付款(buyer→seller `SERVICE_PURCHASE`)、由seller缴消费税，并按仓库顺序`Storage::Output`扣库存。返回`PurchaseResult`{Success, NoMoney, NoSpace, Invalid}。

## 在岗人数(2026-11-16)
- `RunServices`每天先把各组织在岗人数写进脚本`self.employees`(`Job::IsOpen()`且有人)，供没有库存的服务型组织算产能(视频公司)。
- 原来写死在这里的`food`/`video`需求规则(成年人1份饭、未成年半份；按财富0/1/2份视频；预算=成年人余额/30)2026-12-11搬进了Basic的`service_food`/`service_video`，见`Basic/society/service_*.md`。

## 每日送货目的地变量（2026-11-16）

`RunServices`给每个有脚本的组织写：`delivery.count`(今日送货目的地数)、`delivery[i].address`(目的存储房间地址)、`delivery[i].quantity`(今日件数)，旧的更高下标`RemoveValue`。
来源：`industry.GetFlows()`里from/to都非空的城内流向，所有者(`Society::OwnerOf(from存储房间)`)是该组织，目的建筑≠源建筑且**至少有一个房间带车位**(不看房间类型)；按目的建筑合并。
只是给脚本的视觉任务数据，不影响真实物流；城市外流向忽略。

## 脚本转账和余额（2026-12-22）

- `ApplyTransferMoney`：执行`transfer_money`(字段和写法见`Dependence/story/change.md`)。金额按double求值，脚本的整数只有32位(约2147万元)。付款走`Society::Pay`，流水是`Flow::SCRIPT_TRANSFER`，不扣税。
- `FindHolder`：按"种类+名字"找账户，转账和`GET account balance`共用一套规则。组织既能按名字找，也能按它占用的任意房间地址找：岗位脚本只知道自己的`workplace`地址，不知道组织叫什么。
- `Society::AccountOf`：一个账户的四项资产，`GET account balance`和暂停界面共用。
  - 市民：现金、存款、国债本金、股票市值(当前股价×股数，倒闭的组织按0)。
  - 组织和城外：只有现金。
  - 政府：存款和国债是它欠市民的，记成负数，合计就是政府净头寸。
- 没有"转账结果"事件：账户允许为负，转账只会因为写错(找不到人、金额不对)而不执行，脚本要判断就查余额。
