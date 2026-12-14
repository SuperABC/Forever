#include "building_commerce_low.h"

#include "common/utility.h"
#include "common/error.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 两种布局(设计见building_commerce_low.md)，模板北=临街面，都由一次性脚本生成(备份在Saved/CommerceLowLayoutGen)：
	//   超市 preset_commerce_market_{pg+,fg-}：1楼一个大超市(single 0)+后排仓库(row 0)，地下一层停车场(single 0，南北两段车位)；
	//   路边摊 preset_commerce_stalls_<n>：单层前后两排各n间摊位(single 0~n-1前排、n~2n-1后排)，n=2~12。
	enum CommercePlan { PLAN_MARKET, PLAN_STALLS };

	constexpr const char* kComponent = "component_market"; // 超市整栋一个(2026-12-11从component_shop独立出来，organization_market认领)
	constexpr float kSideGap = 0.2f;              // 楼体四周和地块边线之间的空隙
	// 选布局(楼体开间/进深，地图单位)：超市要开间>=50m、进深>=40m(坡道/停车场/仓库排是固定尺寸，检查脚本验到这里)；
	// 路边摊要开间>=30m、进深>=22m(摊位块17m深，前后还要有广场)。都能用就随机，都不能用退回路边摊。
	constexpr float kMarketMinFrontage = 5.f;
	constexpr float kMarketMinDepth = 4.f;
	constexpr float kStallsMinFrontage = 3.f;
	constexpr float kStallsMinDepth = 2.2f;
	// 路边摊：摊位块两头各留4m过道，摊位宽按11m(2026-12-07用户让面积翻倍，原来5.5m)取整算间数，限制在模板有的2~12间里。
	constexpr float kStallEndGap = 0.4f;
	constexpr float kStallWidth = 1.1f;
	constexpr int kMinStalls = 2;
	constexpr int kMaxStalls = 12;
	// 保证全城至少一个超市(2026-12-13)：Assign在第一块放得下的低密度商业地块上显式占一块地(优先开间80m×进深60m，
	// 放不下就按超市最小尺寸)，紧接着创建的这一栋Layout强制排超市。
	constexpr float kGuaranteedMarketFrontage = 8.f;
	constexpr float kGuaranteedMarketDepth = 6.f;
	bool forceMarket = false;

	// 材质(2026-12-07用户给的清单，都是Megascans/Building下的素材文件夹)。
	// 超市：外墙每栋从池子里随机挑两种不一样的，入口门厅(outside_gate*)一种、其余主体(超市、仓库、走廊，含临街立面_front)另一种(用户定)。
	const char* const kMarketWalls[] = {
		"Red_Brick_Wall_tgzpcj3bw", "Old_Plaster_Wall_tihgbicfw", "Stone_Wall_vknfbie", "Decorative_Stone_Tiles_vctnaiwo", "Slate_Stone_Wall_vixiefh",
	};
	constexpr int kMarketWallCount = sizeof(kMarketWalls) / sizeof(kMarketWalls[0]);
	const char* const kMarketWallTags[] = { "outside_market", "outside_warehouse", "outside_corridor" };
	// 路边摊：每栋随机一种，柱子和背靠背那面墙(摊位里看到的那面是inside_stall)都用它。(Rosso_Levanto_Marble用户嫌不好看，去掉了)
	const char* const kStallWalls[] = { "Smooth_Concrete_Wall_uhnlfbvn", "Cracked_Mud_Wall_th5kfeedy" };
	constexpr int kStallWallCount = sizeof(kStallWalls) / sizeof(kStallWalls[0]);
	const char* const kStallWallTags[] = {
		"outside_pillar", "outside_pillar_front", "inside_pillar", "inside_pillar_front", "outside_stall", "inside_stall",
	};
	// 地面(两种布局所有楼层)和楼体四周的空隙。
	constexpr const char* kFloorMaterial = "Concrete_Floor_Tiles_vl0mfjzfw";

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
}

int CommerceLowBuilding::count = 0;

CommerceLowBuilding::CommerceLowBuilding() : id(count++) {
}

const char* CommerceLowBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void CommerceLowBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// direction==-1时的兜底，同ResidenceLowBuilding::Layout。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}

	// 偏好方向：长边正对的路(超市和路边摊都要开间宽)，只有那条边确实有路时才采用。原来是短边朝路。
	int preferredDirection = (quad.GetSizeX() > quad.GetSizeY())
		? (FACE_NORTH + GetRandom(2))
		: (FACE_WEST + GetRandom(2));
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;

	// 楼体占满地块，四周各留固定kSideGap的空隙(铺地面材质)。
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	footprint = BuildingFootprintSpec{ 0.5f, 0.5f,
		max(0.f, quadX - 2.f * kSideGap) / quadX, max(0.f, quadY - 2.f * kSideGap) / quadY };
	const bool depthAlongX = direction == FACE_WEST || direction == FACE_EAST;
	const float bodyX = footprint.sizeRatioX * quadX, bodyY = footprint.sizeRatioY * quadY;
	const float frontage = depthAlongX ? bodyY : bodyX, depth = depthAlongX ? bodyX : bodyY;

	std::vector<int> plans;
	if (frontage >= kMarketMinFrontage && depth >= kMarketMinDepth) plans.push_back(PLAN_MARKET);
	if (frontage >= kStallsMinFrontage && depth >= kStallsMinDepth) plans.push_back(PLAN_STALLS);
	int plan = plans.empty() ? PLAN_STALLS : plans[GetRandom(static_cast<int>(plans.size()))];
	// Assign显式占的那块地紧接着就在这里落地：强制排超市(放不下超市的话留给下一栋放得下的)。
	if (forceMarket && frontage >= kMarketMinFrontage && depth >= kMarketMinDepth) {
		plan = PLAN_MARKET;
		forceMarket = false;
	}

	// 地面：没标签的地面走楼层资产floorMaterial，铺地(pavement)走标签，空隙也是它；天花板/屋顶不登记。
	// 超市室内地面(没标签的，含地下停车场)不登记，保持默认白色(用户2026-12-07)；路边摊没有室内，照铺。
	const std::string floorMaterial = MegascansMaterial(kFloorMaterial);
	FloorAssetSpec assets;
	if (plan != PLAN_MARKET) assets.floorMaterial = floorMaterial;
	SetSurfaceMaterial("pavement", floorMaterial);
	gapMaterial = floorMaterial;

	if (plan == PLAN_MARKET) {
		// 地下一层停车场(层高4m) + 1楼超市(层高6m)，整栋一个component(超市、仓库、停车场都归这家店)。
		basements = 1;
		layers = 1;
		floorHeights = { 0.4f, 0.6f };
		const int mainIndex = GetRandom(kMarketWallCount);
		const int accentIndex = (mainIndex + 1 + GetRandom(kMarketWallCount - 1)) % kMarketWallCount;
		for (const char* tag : kMarketWallTags) {
			SetSurfaceMaterial(tag, MegascansMaterial(kMarketWalls[mainIndex]));
			SetSurfaceMaterial(std::string(tag) + "_front", MegascansMaterial(kMarketWalls[mainIndex]));
		}
		SetSurfaceMaterial("outside_gate", MegascansMaterial(kMarketWalls[accentIndex]));
		SetSurfaceMaterial("outside_gate_front", MegascansMaterial(kMarketWalls[accentIndex]));
		AssignFloor(-1, "preset_commerce_market_pg+", direction, assets);
		AssignRoom(-1, 0, "room_parking", kComponent, 0);
		// 南北两段车位(对称，各一整排，横向是除去两部楼梯以后的宽度)，同common_single：5m一个、小汽车和卡车都能停。
		for (int parking = 0; parking < 2; parking++) {
			AssignParking(-1, 0, parking, 0.5f, { "truck", "car" });
		}
		AssignFloor(0, "preset_commerce_market_fg-", direction, assets);
		AssignRoom(0, 0, "room_market", kComponent, 0);               // 超市：一个大房间(room_market，不按tag)
		ArrangeRow(0, 0, "room_warehouse", 300.f, kComponent, 0);   // 后排仓库
		return;
	}

	// 路边摊：单层，层高4m；每个摊位按stall tag抽房间(退化成room_stall)，不给component，各用抽到的房间自己的(各是一家)。
	const int stalls = min(kMaxStalls, max(kMinStalls, static_cast<int>(roundf((frontage - 2.f * kStallEndGap) / kStallWidth))));
	basements = 0;
	layers = 1;
	floorHeights = { 0.4f };
	const std::string stallWall = MegascansMaterial(kStallWalls[GetRandom(kStallWallCount)]);
	for (const char* tag : kStallWallTags) SetSurfaceMaterial(tag, stallWall);
	AssignFloor(0, "preset_commerce_stalls_" + std::to_string(stalls), direction, assets);
	for (int slot = 0; slot < 2 * stalls; slot++) {
		AssignRoomTag(0, slot, "stall", "room_stall");
	}
}

void CommerceLowBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 保证全城至少一个超市：超市和路边摊是同一个建筑、在Layout里按尺寸随机二选一，全靠随机可能一个超市都没有。
	// 这里在第一块放得下超市的低密度商业地块上显式占一块超市尺寸的地(楼体四周各留kSideGap)，占到的这栋Layout强制排超市；
	// 所有低密度商业地块都放不下就抛异常。机场也在低密度商业区显式占地(building_airport，id排在前面先处理)，这里看到的是它占完以后的空地。
	forceMarket = false;
	const float minFrontage = kMarketMinFrontage + 2.f * kSideGap, minDepth = kMarketMinDepth + 2.f * kSideGap;
	const float wantFrontage = kGuaranteedMarketFrontage + 2.f * kSideGap, wantDepth = kGuaranteedMarketDepth + 2.f * kSideGap;
	for (Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_COMMERCE_LOW) continue;
		for (int dir = FACE_WEST; dir <= FACE_SOUTH; dir++) {
			Lot* targetLot = nullptr;
			float marginStart = 0.f, marginEnd = 0.f, depth = 0.f;
			if (!lot->FindAdaptivePlacement(dir, minFrontage, minDepth, targetLot, marginStart, marginEnd, depth) || !targetLot) continue;
			// FindAdaptivePlacement给的是整块空地(居中)：只占一个角上超市大小的一块，剩下的照常随机填。
			const float edge = (dir == FACE_WEST || dir == FACE_EAST) ? targetLot->GetSizeY() : targetLot->GetSizeX();
			const float frontage = edge - marginStart - marginEnd;
			const float useFrontage = frontage > wantFrontage ? wantFrontage : frontage;
			marginStart = edge - marginEnd - useFrontage; // 贴着空地marginEnd那一端，多出来的开间都留给marginStart
			LotPlacementRequest request;
			request.lot = targetLot;
			request.adaptiveParent = (targetLot != lot) ? lot : nullptr;
			request.direction = dir;
			request.marginStart = marginStart;
			request.marginEnd = marginEnd;
			request.depth = depth > wantDepth ? wantDepth : depth;
			emit(context, request);
			forceMarket = true;
			return;
		}
	}
	THROW_EXCEPTION(DataException, "building_commerce_low: no low-density commerce lot can fit a supermarket (needs frontage >= "
		+ std::to_string(minFrontage) + " and depth >= " + std::to_string(minDepth) + "), the city would have no supermarket");
}

float CommerceLowBuilding::RandomAcreage() {
	return 3000.f + 3000.f * GetRandom(1000) / 1000.f; // 3000~6000线性随机(2026-12-07用户改)
}

float CommerceLowBuilding::GetAcreageMin() {
	return 3000.f;
}

float CommerceLowBuilding::GetAcreageMax() {
	return 6000.f;
}

float CommerceLowBuilding::GetPower(AREA_TYPE area) {
	// 只在商店低密度分区上有权重，和其余类型的分区互斥，见building_commerce_low.md。
	if (area == AREA_COMMERCE_LOW) {
		return 1.f;
	}
	return 0.f;
}
