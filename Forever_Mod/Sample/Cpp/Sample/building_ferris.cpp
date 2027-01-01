#include "building_ferris.h"

#include "common/utility.h"

#include <algorithm>

using namespace std;

// 整座摩天轮是一个Actor蓝图(Forever_Mod/Sample/UE/Sample/Scripts/make_ferris_blueprint.py生成，父类是主程序的ASceneElement，
// 显示距离填在蓝图里)。模型是自己建的(Forever_UE/Tools/Internal/Props/fam_ferris.py)：真实尺寸，原点在轮心正下方的地面，
// 转轮平面沿东西方向，上客站台在北侧——和楼层模板的"朝北"(face=2)约定一致；实际朝向不同时Core会自动旋转。
#define FERRIS_ACTOR_PATH "/Sample/Actor/BP_FerrisWheel"

// 1地图单位=10米。
// "楼体"只取站台那一块(东西12米、南北5.35米，站台内沿离转轮平面1.15米、外沿6.5米)：没有墙和楼板，只是玩家走上站台时算进了这栋建筑。
// 楼体放在地块正中，所以转轮平面在地块中线往后(南)3.825米。
#define FERRIS_BODY_X 1.2f
#define FERRIS_BODY_Y 0.535f
#define FERRIS_WHEEL_BEHIND_BODY 0.3825f
// 一层、3米高：只用来铺地和做进出检测，没有模板，也没有房间。
#define FERRIS_FLOOR_HEIGHT 0.3f
// 地块里楼体以外的地面：主程序的石板铺地(只按路径引用，运行时由主程序提供)。铺地是一层板，上表面比楼体的地面基准高19厘米，
// 摩天轮的模型要站在铺地上面，所以整体抬高这么多(静态网格标outdoor时主程序会自己抬，Actor不会)。
#define FERRIS_GAP_MATERIAL "/Game/Asset/Core/Building/Material/Flagstone.Flagstone"
#define FERRIS_PAVING_TOP 0.019f

// 占地要求(地图单位)：沿路和进深都至少40米。只要求底座(支架墩子东西向约30米、连站台南北向约12米)落在地块里；
// 转轮连轿厢约62米宽，可以伸出地块(用户2026-12-22定)。
#define FERRIS_MIN_FRONTAGE 4.f
#define FERRIS_MIN_DEPTH 4.f
// 切剩下的地最窄也要有40米，不够就不切、整条边都占掉。
#define FERRIS_MIN_REMAINDER 4.f
// Core在切出来的两块地之间留的小路宽度(见geometry.md)。
#define FERRIS_PATH_WIDTH 1.f

int FerrisBuilding::count = 0;

FerrisBuilding::FerrisBuilding() : id(count++) {
}

const char* FerrisBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void FerrisBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// FillRemainder落地传进来的是-1，站台朝哪边要靠direction决定，所以从有真实边界路的方向里随机挑一个回写。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	int face = direction >= 0 ? direction : FACE_NORTH;
	bool axesSwapped = (face == FACE_WEST || face == FACE_EAST);

	// 不缩放：轿厢要进得去人。转轮连轿厢约62米宽，地块沿路不到这么宽时两头悬在地块外面的半空(允许，最低也离地3米多)；底座约30米宽，Assign占的地至少40米。
	float bodySizeX = axesSwapped ? FERRIS_BODY_Y : FERRIS_BODY_X;
	float bodySizeY = axesSwapped ? FERRIS_BODY_X : FERRIS_BODY_Y;
	footprint.centerRatioX = 0.5f;
	footprint.centerRatioY = 0.5f;
	footprint.sizeRatioX = quad.GetSizeX() > 0.f ? min(1.f, bodySizeX / quad.GetSizeX()) : 1.f;
	footprint.sizeRatioY = quad.GetSizeY() > 0.f ? min(1.f, bodySizeY / quad.GetSizeY()) : 1.f;
	gapMaterial = FERRIS_GAP_MATERIAL;

	basements = 0;
	layers = 1;
	floorHeights = { FERRIS_FLOOR_HEIGHT };

	DecorationSpec spec;
	spec.assetPath = FERRIS_ACTOR_PATH;
	spec.position = { 0.5f, 0.f, 0.5f, FERRIS_WHEEL_BEHIND_BODY }; // 楼体局部、按朝北写：+y是南(后)
	spec.z = FERRIS_PAVING_TOP;
	spec.yaw = 0.f;
	AddDecoration(spec);
}

void FerrisBuilding::Assign(const vector<const Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 全城只放一座：按lots的顺序，第一块放得下的高密度商业地块。贴着有路的一边取一个角，规则见building_ferris.md"放在哪块地"。
	for (const Lot* lot : lots) {
		if (!lot || lot->GetArea() != AREA_COMMERCE_HIGH) continue;

		for (int dir = FACE_WEST; dir <= FACE_SOUTH; dir++) {
			const Lot* targetLot;
			float marginStart, marginEnd, depth;
			if (!lot->FindAdaptivePlacement(dir, FERRIS_MIN_FRONTAGE, FERRIS_MIN_DEPTH, targetLot, marginStart, marginEnd, depth)) continue;

			// FindAdaptivePlacement给的是居中摆、剩30米就切的结果；这里按命中的那块空地自己算：
			// 要么整条边占满，要么切完剩下的那块最窄也有FERRIS_MIN_REMAINDER。
			const bool depthAlongX = (dir == FACE_WEST || dir == FACE_EAST);
			const float frontage = depthAlongX ? targetLot->GetSizeY() : targetLot->GetSizeX();
			const float lotDepth = depthAlongX ? targetLot->GetSizeX() : targetLot->GetSizeY();
			// 沿路：只切一刀(摆在一个角上)，切口处有一条小路，剩下的宽度=空隙-小路。
			float frontageLeft = frontage - FERRIS_MIN_FRONTAGE;
			if (frontageLeft < FERRIS_PATH_WIDTH + FERRIS_MIN_REMAINDER) frontageLeft = 0.f;
			// 进深：背后本来就有路时Core直接一分为二、不加小路，否则也隔一条小路。
			const float backPath = targetLot->GetBoundaryRoad(dir ^ 1) ? 0.f : FERRIS_PATH_WIDTH;
			const float depthLeft = lotDepth - FERRIS_MIN_DEPTH;
			depth = (depthLeft < backPath + FERRIS_MIN_REMAINDER) ? lotDepth : FERRIS_MIN_DEPTH;

			LotPlacementRequest request;
			request.lot = targetLot;
			request.adaptiveParent = (targetLot != lot) ? lot : nullptr;
			request.direction = dir;
			request.marginStart = frontageLeft;
			request.marginEnd = 0.f;
			request.depth = depth;
			emit(context, request);
			return;
		}
	}
}

float FerrisBuilding::RandomAcreage() {
	return 3000.f + GetRandom(1000) / 1000.f * 2000.f;
}

float FerrisBuilding::GetAcreageMin() {
	return 3000.f;
}

float FerrisBuilding::GetAcreageMax() {
	return 5000.f;
}

float FerrisBuilding::GetPower(AREA_TYPE area) {
	// 不参加按权重的随机填充：全城只有Assign放的那一座。
	return 0.f;
}
