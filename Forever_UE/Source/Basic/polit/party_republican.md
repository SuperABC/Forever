# party_republican.h / party_republican.cpp

## 职责

`RepublicanParty`(`party_republican`)：共和党。它提议比默认更高的企业税、所得税、消费税、房租税和进口关税，更高的退休金/失业补助/未成年补助，以及更低的移民目标比例(1.2，默认1.5，即收紧移民)。

## 关键设计

- 提议是**固定目标值**，每次选举前`Propose`都重填同一组数(不看当前值)；Core把它换算成相对当前值的比例并夹到[0.9, 1.1]，所以政策每月最多朝目标走10%，到了目标就不再动。目标值写成文件顶部`REPUBLICAN_*`宏：

| 政策 | 目标值 |
|---|---|
| `PolicyId::kCorporateTax` | 50 |
| `PolicyId::kIncomeTax` | 30 |
| `PolicyId::kConsumptionTax` | 15 |
| `PolicyId::kRentTax` | 30 |
| `PolicyId::kImportTariff` | 40 |
| `PolicyId::kRetirementPension` | 8000 |
| `PolicyId::kUnemploymentBenefit` | 8000 |
| `PolicyId::kMinorAllowance` | 3000 |
| `PolicyId::kImmigrationRatio` | 1.2 |

- `GetCongress`忽略月份参数，恒返回每月1号12:00-15:00(调试用，便于PIE验证第一天的党内选举)。
- `ChooseMeetingRoom`发Get `random room`(type=`room_meeting`)，地址写进`meetingAddress`；和别的党重叠由Core重调(最多4次)。
- `AssignPowers`：每个关联政策的权力随机挑1名党员(见`party_common.md`)；没有关联政策的权力不指派。党首目前不参与指派。
- `SetProperty`里`memberCount = REPUBLICAN_MEMBERS`(12)：新开局时Core从成年市民里随机抽这么多人入党。

## 依赖关系

- 依赖：`Dependence/polit/party_mod.h`、`agenda.h`、`party_common.h`。

## 显示名
重写`GetDisplay()`返回"共和党"，短信/党首事件的`$$local.party_name`用它(`Party::GetDisplayName`)。`GetName()`仍是每个实例唯一的`RepublicanParty<n>`(ModTest要求两个实例不同名)。
