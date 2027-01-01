#pragma once

#include "CoreMinimal.h"
#include "map/geometry.h"

class Map;

// 水面的形状只有一个定义：水面高度(x,y,t) = 基准水位(x,y) + 浪幅(x,y) × 波浪(x,y,t)。
// 波浪是WaterWave.h的统一表达式；基准水位和浪幅是"水面场"：定义在地形格的角点上、格内双线性插值，开局由地图算一次，之后不变。
// 水面网格(顶点)、水下后处理(相机所在格的4个角经MPC传给材质)和这里的QuerySurface用的是同一份场，三处结果一致。详见WaterWave.md。
// 函数都带FOREVER_API：测试模块(Source/Test/UE)也要调。
namespace ForeverWater {
	constexpr float kMapUnitCm = MapGeometry::kMapUnitCm; // 地图1单位=10米=1000厘米，和Core/UE其他位置共用

	// 由地图算出水面场(UForeverWaterFrameworkComponent::GenerateWater调，游戏线程，一局一次)；ClearField在一局结束时调。
	// 没建场(或者传进来的不是建场用的那张地图)时QuerySurface会现建一次。
	FOREVER_API void BuildField(Map* map);
	FOREVER_API void ClearField();

	// 角点(cx∈[0,宽]，cy∈[0,高])的基准水位(厘米)和浪幅系数(0~1，要再乘GetWaveAmplitude)。越界的下标夹到边上。
	// 角点水位=相邻有水格里最高的水位(河流水面因此是连续的斜面)；四周都没水的角点取最近有水角点的水位(只有远处很粗的网格会用到)。
	// 浪幅系数=离岸系数×水深系数：离最近的陆地格不到kOpenCells格、水深不到kDeepMeters米都会压小，贴着岸的角点是0
	// (浪不会从沙滩里穿出来)；河道窄，自然就小。只看地图上的水和地形，不区分是哪种地形mod。
	FOREVER_API float CornerLevel(int cx, int cy);
	FOREVER_API float CornerAmplitude(int cx, int cy);
	FOREVER_API bool CellHasWater(int x, int y);

	// 地图坐标(element)处的基准水位(厘米)和浪幅系数：所在格4个角的双线性插值。
	FOREVER_API void SampleField(float mapX, float mapY, float& outBaseZ, float& outAmplitude);

	// 浪幅(厘米，最高的浪尖比基准水位高这么多)。水面组件每帧按自己的属性设，材质那边读MPC_Water里的同一个值。
	FOREVER_API void SetWaveAmplitude(float amplitudeCm);
	FOREVER_API float GetWaveAmplitude();

	// 世界坐标处的水面高度查询：玩家游泳(AForeverCharacter::QueryWater)、船的浮力(ABoatElement)和其它载具的通用水体受力
	// (AVehicleElement::ApplyWaterForces)共用这一份。
	// 格子有水返回true：outSurfaceZ=基准水位+波浪(cm)，outBedZ=水底/地面高度(cm)，outBaseSurfaceZ(可空)=不含波浪的基准水位。
	// 没水/越界/没有地图返回false(输出不动)。
	// 注意：沙滩格子也算有水(水位略高于地面)，此时outBedZ可能高于outSurfaceZ。
	FOREVER_API bool QuerySurface(Map* map, const FVector& worldLocation, double timeSeconds,
		float& outSurfaceZ, float& outBedZ, float* outBaseSurfaceZ = nullptr);

	// 世界坐标是否在地形表面(Map::SampleHeight，含1/16细化高度)以下——海底隧道里的玩家/相机就是这种情况：
	// 格子虽然有水，但人在地面之下的隧道里，不在水中。玩家游泳、水下后处理和载具通用水体受力(隧道里的车)用它把"在地下"的位置排除出水体；
	// 船的浮力不用(船的探测点贴着岸边地形时可能略低于地面，仍要有浮力)。越界/没有地图返回false。
	FOREVER_API bool IsBelowTerrain(Map* map, const FVector& worldLocation);
}
