#pragma once

#include "class.h"
#include "common/utility.h"

#include <cstdint>
#include <vector>


// 离开城市：一户里所有在场的成年人净资产都为负，整户搬走。详见emigration.md。
class Emigration {
public:
	// 净资产(分)：账户余额 + 存款 + 国债本金 + 持股按当前股价的市值。
	static int64_t NetWorth(const Society& society, const Citizen* citizen);

	// 月度检查所有户，满足条件的整户离开，返回离开的全部市民。protectedCitizen所在的户跳过（玩家当前控制的人）。
	static std::vector<Citizen*> Monthly(Society& society, const std::vector<Room*>& rooms, const Time& now,
		const Citizen* protectedCitizen, Map* map = nullptr, Traffic* traffic = nullptr);

	// 清算成现金：股票按市价卖给组织库存股、存款取回、国债提前赎回，之后全部资产都在账户余额里。
	// 离城和被移除共用；自然死亡不变卖，遗产原样过户，见Demography::Bequeath。
	static void Liquidate(Society& society, Citizen* citizen);

	// 剧情移除一个市民(remove_npc)：按离城结算(Settle)，打上removed，移出住户。只移这一个人，不连带整户；
	// 已经不在场(死亡/离城/已移除)的什么都不做。map用于清全城房产房主并转为政府所有，traffic用于待删名下车辆。
	static void Remove(Society& society, const std::vector<Room*>& rooms, Citizen* citizen, Map* map = nullptr, Traffic* traffic = nullptr);

private:
	// 离城和被移除共用的结算：清算股票/存款/国债，余额归零(负的核销、正的带走)，放弃名下房间。
	static void Settle(Society& society, const std::vector<Room*>& rooms, Citizen* citizen, Map* map, Traffic* traffic);

	// 一个市民离开：Settle，打上departed，移出住户。
	static void Depart(Society& society, const std::vector<Room*>& rooms, Citizen* citizen, Map* map, Traffic* traffic);
};
