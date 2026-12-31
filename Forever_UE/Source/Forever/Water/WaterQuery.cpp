#include "Water/WaterQuery.h"

#include "Water/WaterWave.h"

#include "map/map.h"

#include <vector>

namespace ForeverWaterFieldDetail {
	// 名字都带WaterField前缀：合并编译(unity)时别的文件也能看到这个命名空间里的东西。
	constexpr int kOpenCells = 8;      // 离最近的陆地格这么多格以外，离岸系数才到1
	constexpr float kDeepMeters = 3.f; // 水深这么多米以上，水深系数才到1

	struct FWaterField {
		const Map* owner = nullptr;
		int width = 0, height = 0;
		std::vector<uint8> wet;    // 每格有没有水
		std::vector<float> level;  // 每个角点的基准水位(厘米)，(width+1)*(height+1)
		std::vector<float> amplitude; // 每个角点的浪幅系数(0~1)
	};
	FWaterField GField;
	float GWaveAmplitudeCm = 40.f;

	float FieldSmoothStep(float v) {
		v = FMath::Clamp(v, 0.f, 1.f);
		return v * v * (3.f - 2.f * v);
	}
}


void ForeverWater::ClearField() {
	ForeverWaterFieldDetail::GField = ForeverWaterFieldDetail::FWaterField();
}

void ForeverWater::BuildField(Map* map) {
	ForeverWaterFieldDetail::GField = ForeverWaterFieldDetail::FWaterField();
	if (!map) return;
	const auto [width, height] = map->GetSize();
	if (width <= 0 || height <= 0) return;
	ForeverWaterFieldDetail::FWaterField field;
	field.owner = map;
	field.width = width;
	field.height = height;
	field.wet.assign((size_t)width * height, 0);
	std::vector<float> cellLevel((size_t)width * height, 0.f);
	bool anyWater = false;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const auto [hasWater, waterLevel] = map->GetWater(x, y);
			if (!hasWater) continue;
			field.wet[(size_t)y * width + x] = 1;
			cellLevel[(size_t)y * width + x] = waterLevel * kMapUnitCm;
			anyWater = true;
		}
	}
	const int cornersX = width + 1, cornersY = height + 1;
	field.level.assign((size_t)cornersX * cornersY, 0.f);
	field.amplitude.assign((size_t)cornersX * cornersY, 0.f);
	if (!anyWater) {
		ForeverWaterFieldDetail::GField = std::move(field);
		return;
	}

	// 每格到最近陆地格的距离(格数，8邻域)：陆地=0。地图外面不算陆地(海一直连到地图边)。
	std::vector<int> landDistance((size_t)width * height, INT_MAX);
	std::vector<int> queue;
	queue.reserve((size_t)width * height);
	for (int i = 0; i < width * height; i++) {
		if (!field.wet[i]) { landDistance[i] = 0; queue.push_back(i); }
	}
	for (size_t head = 0; head < queue.size(); head++) {
		const int index = queue[head];
		const int x = index % width, y = index / width;
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				const int nx = x + dx, ny = y + dy;
				if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
				const int neighbor = ny * width + nx;
				if (landDistance[neighbor] != INT_MAX) continue;
				landDistance[neighbor] = landDistance[index] + 1;
				queue.push_back(neighbor);
			}
		}
	}

	// 角点水位=相邻有水格里最高的；浪幅系数=离岸系数×水深系数。
	std::vector<uint8> valid((size_t)cornersX * cornersY, 0);
	std::vector<int> cornerQueue;
	for (int cy = 0; cy < cornersY; cy++) {
		for (int cx = 0; cx < cornersX; cx++) {
			float best = 0.f;
			bool found = false;
			int openCells = INT_MAX;
			for (int dy = -1; dy <= 0; dy++) {
				for (int dx = -1; dx <= 0; dx++) {
					const int x = cx + dx, y = cy + dy;
					if (x < 0 || y < 0 || x >= width || y >= height) continue;
					const size_t cell = (size_t)y * width + x;
					openCells = FMath::Min(openCells, landDistance[cell]);
					if (!field.wet[cell]) continue;
					if (!found || cellLevel[cell] > best) best = cellLevel[cell];
					found = true;
				}
			}
			if (!found) continue;
			const size_t corner = (size_t)cy * cornersX + cx;
			field.level[corner] = best;
			valid[corner] = 1;
			cornerQueue.push_back((int)corner);
			if (openCells == INT_MAX) openCells = ForeverWaterFieldDetail::kOpenCells; // 整张图没有陆地
			const float ground = map->SampleHeight(FMath::Min((float)cx, width - 0.001f), FMath::Min((float)cy, height - 0.001f)) * kMapUnitCm;
			const float depthMeters = (best - ground) / 100.f;
			field.amplitude[corner] = ForeverWaterFieldDetail::FieldSmoothStep((float)openCells / ForeverWaterFieldDetail::kOpenCells) * ForeverWaterFieldDetail::FieldSmoothStep(depthMeters / ForeverWaterFieldDetail::kDeepMeters);
		}
	}
	// 四周都没水的角点：取最近有水角点的水位(4邻域向外铺)，浪幅系数保持0。
	for (size_t head = 0; head < cornerQueue.size(); head++) {
		const int corner = cornerQueue[head];
		const int cx = corner % cornersX, cy = corner / cornersX;
		const int nx[4] = { cx - 1, cx + 1, cx, cx }, ny[4] = { cy, cy, cy - 1, cy + 1 };
		for (int k = 0; k < 4; k++) {
			if (nx[k] < 0 || ny[k] < 0 || nx[k] >= cornersX || ny[k] >= cornersY) continue;
			const size_t neighbor = (size_t)ny[k] * cornersX + nx[k];
			if (valid[neighbor]) continue;
			valid[neighbor] = 1;
			field.level[neighbor] = field.level[corner];
			cornerQueue.push_back((int)neighbor);
		}
	}
	ForeverWaterFieldDetail::GField = std::move(field);
}

float ForeverWater::CornerLevel(int cx, int cy) {
	if (ForeverWaterFieldDetail::GField.level.empty()) return 0.f;
	cx = FMath::Clamp(cx, 0, ForeverWaterFieldDetail::GField.width);
	cy = FMath::Clamp(cy, 0, ForeverWaterFieldDetail::GField.height);
	return ForeverWaterFieldDetail::GField.level[(size_t)cy * (ForeverWaterFieldDetail::GField.width + 1) + cx];
}

float ForeverWater::CornerAmplitude(int cx, int cy) {
	if (ForeverWaterFieldDetail::GField.amplitude.empty()) return 0.f;
	cx = FMath::Clamp(cx, 0, ForeverWaterFieldDetail::GField.width);
	cy = FMath::Clamp(cy, 0, ForeverWaterFieldDetail::GField.height);
	return ForeverWaterFieldDetail::GField.amplitude[(size_t)cy * (ForeverWaterFieldDetail::GField.width + 1) + cx];
}

bool ForeverWater::CellHasWater(int x, int y) {
	if (x < 0 || y < 0 || x >= ForeverWaterFieldDetail::GField.width || y >= ForeverWaterFieldDetail::GField.height) return false;
	return ForeverWaterFieldDetail::GField.wet[(size_t)y * ForeverWaterFieldDetail::GField.width + x] != 0;
}

void ForeverWater::SampleField(float mapX, float mapY, float& outBaseZ, float& outAmplitude) {
	// 这个插值在材质里(MF_WaterSurface/PP_Underwater的Custom节点)有一份一模一样的：先沿x插值两次，再沿y插值一次。
	const int cx = FMath::Clamp(FMath::FloorToInt(mapX), 0, FMath::Max(ForeverWaterFieldDetail::GField.width - 1, 0));
	const int cy = FMath::Clamp(FMath::FloorToInt(mapY), 0, FMath::Max(ForeverWaterFieldDetail::GField.height - 1, 0));
	const float fx = mapX - cx, fy = mapY - cy;
	const float level0 = CornerLevel(cx, cy), level1 = CornerLevel(cx + 1, cy), level2 = CornerLevel(cx, cy + 1), level3 = CornerLevel(cx + 1, cy + 1);
	const float low = level0 + (level1 - level0) * fx, high = level2 + (level3 - level2) * fx;
	outBaseZ = low + (high - low) * fy;
	const float amp0 = CornerAmplitude(cx, cy), amp1 = CornerAmplitude(cx + 1, cy), amp2 = CornerAmplitude(cx, cy + 1), amp3 = CornerAmplitude(cx + 1, cy + 1);
	const float ampLow = amp0 + (amp1 - amp0) * fx, ampHigh = amp2 + (amp3 - amp2) * fx;
	outAmplitude = ampLow + (ampHigh - ampLow) * fy;
}

void ForeverWater::SetWaveAmplitude(float amplitudeCm) {
	ForeverWaterFieldDetail::GWaveAmplitudeCm = FMath::Max(amplitudeCm, 0.f);
}

float ForeverWater::GetWaveAmplitude() {
	return ForeverWaterFieldDetail::GWaveAmplitudeCm;
}

bool ForeverWater::QuerySurface(Map* map, const FVector& worldLocation, double timeSeconds,
	float& outSurfaceZ, float& outBedZ, float* outBaseSurfaceZ)
{
	if (!map) return false;
	if (ForeverWaterFieldDetail::GField.owner != map) BuildField(map); // 水面组件还没建场(无界面测试等)：现建一次

	// 先判范围：Map::GetWater越界会打警告，这里每帧调用，不能刷屏。
	const float mapX = worldLocation.X / kMapUnitCm, mapY = worldLocation.Y / kMapUnitCm;
	if (!CellHasWater(FMath::FloorToInt(mapX), FMath::FloorToInt(mapY))) return false;

	float baseSurfaceZ = 0.f, amplitude = 0.f;
	SampleField(mapX, mapY, baseSurfaceZ, amplitude);
	if (outBaseSurfaceZ) *outBaseSurfaceZ = baseSurfaceZ;
	// 波浪：和水面材质的顶点偏移同一个表达式(ForeverWater::WaveHeight)，时间用世界时间(材质读的MPC WaterTime也是它)。
	// 离相机远的地方水面网格画的浪层数少一些(按LOD级数减淡)，这里一律按全部层数算，差的是几厘米以内的细浪。
	outSurfaceZ = baseSurfaceZ;
	if (amplitude > 0.f) {
		outSurfaceZ += amplitude * ForeverWaterFieldDetail::GWaveAmplitudeCm * ForeverWater::WaveHeight(worldLocation.X, worldLocation.Y, static_cast<float>(timeSeconds));
	}
	outBedZ = map->SampleHeight(mapX, mapY) * kMapUnitCm;
	return true;
}

bool ForeverWater::IsBelowTerrain(Map* map, const FVector& worldLocation)
{
	if (!map) return false;
	auto [width, height] = map->GetSize();
	const float mapX = worldLocation.X / kMapUnitCm;
	const float mapY = worldLocation.Y / kMapUnitCm;
	if (mapX < 0.f || mapY < 0.f || mapX >= width || mapY >= height) return false;
	return worldLocation.Z < map->SampleHeight(mapX, mapY) * kMapUnitCm;
}
