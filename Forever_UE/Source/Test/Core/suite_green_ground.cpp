#include "suites.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "test_framework.h"
#include "world_build.h"

#include "common/archive.h"
#include "common/json.h"
#include "map/building.h"
#include "map/green.h"
#include "map/map.h"
#include "map/polygon.h"
#include "map/zone.h"

using namespace std;

// green_ground套件：绿化区每条边的材质段和绿化区地面(见Core/map/green.md"边的材质段""地面")。
//   夹具 Tools/MapEditor/samples/green_ground.roadnet/.terrain(tests/make_green_ground.js生成)：一块绿化区上边贴着两块地(里面的建筑由
//   游戏随机放)、中间有一片不可建设的坡地；另一块四周只有路。config仅换路网/地形mod。
//   只查通用规则，不看具体是哪个建筑mod：
//     - 每条边的段按t从小到大正好盖住[0,1]，相邻两段材质不同；
//     - 每个非空段都确实有一栋楼或一个园区的quad边贴着(两端离绿化边所在直线不超过0.1、盖住这一段的中点)，材质对得上；
//     - 最长材质=按段长重新统计的结果，绿化区的地面材质是它(mod不铺地面时为空)；
//     - 地面三角形都在多边形内、在可建设格子上，z=该格子的高度，总面积=多边形∩可建设格子的面积(细网格独立估算)；
//     - 存档往返后段、地面材质、朝向不变。
//   夹具有效性：至少一块绿化区用上了相邻材质、至少一块有被跳过的不可建设部分、至少一块没有相邻材质但铺了地面(mod默认材质)。

namespace {
	constexpr float kTol = 0.1f;

	// 旋转矩形4个角(同Map::ComputeGreenEdgeGaps的约定，这里独立再写一遍)。
	void Corners(float cx, float cy, float sx, float sy, float rot, float (&xs)[4], float (&ys)[4]) {
		const float c = cosf(rot), s = sinf(rot), hx = sx * 0.5f, hy = sy * 0.5f;
		const float lx[4] = { -hx, hx, hx, -hx }, ly[4] = { -hy, -hy, hy, hy };
		for (int i = 0; i < 4; i++) { xs[i] = cx + lx[i] * c - ly[i] * s; ys[i] = cy + lx[i] * s + ly[i] * c; }
	}

	// 有没有一个quad边贴着绿化边(a->b)、盖住参数t处的点，而且材质是material。
	bool SomeQuadCovers(const Map& map, float ax, float ay, float bx, float by, float t, const string& material) {
		const float length = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
		const float ux = (bx - ax) / length, uy = (by - ay) / length;
		auto covers = [&](float cx, float cy, float sx, float sy, float rot) {
			float xs[4], ys[4];
			Corners(cx, cy, sx, sy, rot, xs, ys);
			for (int k = 0; k < 4; k++) {
				const int m = (k + 1) % 4;
				const float d0 = (xs[k] - ax) * -uy + (ys[k] - ay) * ux, d1 = (xs[m] - ax) * -uy + (ys[m] - ay) * ux;
				if (fabsf(d0) > kTol || fabsf(d1) > kTol) continue;
				float t0 = ((xs[k] - ax) * ux + (ys[k] - ay) * uy) / length, t1 = ((xs[m] - ax) * ux + (ys[m] - ay) * uy) / length;
				if (t0 > t1) swap(t0, t1);
				if (t0 <= t + 1e-4f && t <= t1 + 1e-4f) return true;
			}
			return false;
		};
		for (const auto& [name, building] : map.GetBuildings()) {
			if (building && building->GetGapMaterialPath() == material
				&& covers(building->GetPosX(), building->GetPosY(), building->GetSizeX(), building->GetSizeY(), building->GetRotation())) return true;
		}
		for (const auto& [name, zone] : map.GetZones()) {
			if (zone && zone->GetGapMaterialPath() == material
				&& covers(zone->GetPosX(), zone->GetPosY(), zone->GetSizeX(), zone->GetSizeY(), zone->GetRotation())) return true;
		}
		return false;
	}

	// 多边形∩可建设格子的面积：细网格(每格step×step)中心点计数。
	double BuildableArea(const Map& map, const vector<float>& polygon, float step, double& polygonArea) {
		float minX, minY, maxX, maxY;
		PolygonBounds(polygon, minX, minY, maxX, maxY);
		long long inside = 0, buildable = 0;
		for (float y = minY + step * 0.5f; y < maxY; y += step) {
			for (float x = minX + step * 0.5f; x < maxX; x += step) {
				if (!PointInPolygon(polygon, x, y)) continue;
				inside++;
				if (map.IsConstruction(static_cast<int>(floorf(x)), static_cast<int>(floorf(y)))) buildable++;
			}
		}
		polygonArea = inside * double(step) * step;
		return buildable * double(step) * step;
	}

	double Perimeter(const vector<float>& polygon) {
		const int n = static_cast<int>(polygon.size() / 2);
		double sum = 0.0;
		for (int i = 0; i < n; i++) {
			const int j = (i + 1) % n;
			sum += hypot(double(polygon[2 * j]) - polygon[2 * i], double(polygon[2 * j + 1]) - polygon[2 * i + 1]);
		}
		return sum;
	}

	int materialSegments = 0;

	void CheckGreen(const Map& map, const Green* green, int index, int& usedAdjacent, int& skippedUnbuildable, int& usedDefault) {
		TestRun& run = TestRun::Get();
		const string label = "green " + to_string(index) + " (" + green->GetName() + ")";
		const vector<float>& polygon = green->GetPolygon();
		const int n = static_cast<int>(polygon.size() / 2);
		const auto& gaps = green->GetEdgeGaps();
		run.Check(static_cast<int>(gaps.size()) == n, label + ": one segment list per edge", to_string(gaps.size()) + " vs " + to_string(n));
		if (static_cast<int>(gaps.size()) != n) return;

		// 段的结构 + 每个非空段独立再验 + 按段长重新统计材质
		string structure, unsupported;
		vector<pair<string, double>> totals;
		for (int e = 0; e < n; e++) {
			const auto& segments = gaps[e];
			const float ax = polygon[2 * e], ay = polygon[2 * e + 1], bx = polygon[2 * ((e + 1) % n)], by = polygon[2 * ((e + 1) % n) + 1];
			const double length = hypot(double(bx) - ax, double(by) - ay);
			if (segments.empty() || fabsf(segments.front().t0) > 1e-6f || fabsf(segments.back().t1 - 1.f) > 1e-6f) {
				if (structure.empty()) structure = "edge " + to_string(e) + " segments do not span [0,1]";
				continue;
			}
			for (size_t k = 0; k < segments.size(); k++) {
				const GreenGapSegment& s = segments[k];
				if (s.t1 <= s.t0 || (k > 0 && (fabsf(segments[k - 1].t1 - s.t0) > 1e-6f || segments[k - 1].material == s.material))) {
					if (structure.empty()) structure = "edge " + to_string(e) + " segment " + to_string(k) + " is empty, leaves a gap or repeats the previous material";
				}
				if (s.material.empty()) continue;
				materialSegments++;
				if (!SomeQuadCovers(map, ax, ay, bx, by, (s.t0 + s.t1) * 0.5f, s.material) && unsupported.empty()) {
					unsupported = "edge " + to_string(e) + " segment " + to_string(k) + " (" + s.material + ") has no building/zone quad edge along it";
				}
				auto total = find_if(totals.begin(), totals.end(), [&](const auto& item) { return item.first == s.material; });
				if (total == totals.end()) totals.emplace_back(s.material, (s.t1 - s.t0) * length);
				else total->second += (s.t1 - s.t0) * length;
			}
		}
		run.Check(structure.empty(), label + ": every edge's segments cover [0,1] in order with no repeats", structure);
		run.Check(unsupported.empty(), label + ": every material segment lies along a building or zone with that gap material", unsupported);

		string longest;
		double best = 0.0;
		for (const auto& [material, total] : totals) if (total > best + 1e-6) { best = total; longest = material; }
		const string& ground = green->GetGroundMaterialPath();
		if (!longest.empty()) {
			run.Check(ground.empty() || ground == longest, label + ": the ground uses the longest adjacent gap material", ground + " vs " + longest);
			if (ground == longest) usedAdjacent++;
		}
		else if (!ground.empty()) usedDefault++;

		// 地面三角形
		vector<float> xyz;
		vector<int> tris;
		vector<float> walls;
		map.BuildGreenGround(green, xyz, tris, &walls);
		if (ground.empty()) {
			run.Check(xyz.empty() && tris.empty(), label + ": a green without ground material builds no ground");
			return;
		}
		string bad;
		double area = 0.0;
		const int vertexCount = static_cast<int>(xyz.size() / 3);
		for (size_t i = 0; i + 2 < tris.size(); i += 3) {   // 发现问题也接着累加面积，面积检查要用
			const int a = tris[i], b = tris[i + 1], c = tris[i + 2];
			if (a < 0 || b < 0 || c < 0 || a >= vertexCount || b >= vertexCount || c >= vertexCount) { bad = "index out of range"; break; }
			const double ta = 0.5 * ((double(xyz[3 * b]) - xyz[3 * a]) * (double(xyz[3 * c + 1]) - xyz[3 * a + 1]) - (double(xyz[3 * c]) - xyz[3 * a]) * (double(xyz[3 * b + 1]) - xyz[3 * a + 1]));
			area += ta;
			if (ta <= 1e-9 && bad.empty()) bad = "triangle " + to_string(i / 3) + " has area " + to_string(ta);
			const float cx = (xyz[3 * a] + xyz[3 * b] + xyz[3 * c]) / 3.f, cy = (xyz[3 * a + 1] + xyz[3 * b + 1] + xyz[3 * c + 1]) / 3.f;
			const int ex = static_cast<int>(floorf(cx)), ey = static_cast<int>(floorf(cy));
			if (!bad.empty()) continue;
			if (!PointInPolygon(polygon, cx, cy)) bad = "triangle " + to_string(i / 3) + " is outside the polygon";
			else if (!map.IsConstruction(ex, ey)) bad = "triangle " + to_string(i / 3) + " is on an unbuildable cell";
			for (int v : { a, b, c }) {
				if (fabsf(xyz[3 * v + 2] - map.GetHeight(ex, ey)) > 1e-5f && bad.empty()) bad = "triangle " + to_string(i / 3) + " is not at its cell's height";
				// 同一块三角形落在一个格子行里(顶点y在[ey,ey+1])
				if ((xyz[3 * v + 1] < ey - 1e-4f || xyz[3 * v + 1] > ey + 1 + 1e-4f) && bad.empty()) bad = "triangle " + to_string(i / 3) + " spans more than one row of cells";
			}
		}
		run.Check(bad.empty() && !tris.empty(), label + ": ground triangles lie inside the polygon on buildable cells at the cell height", bad.empty() ? to_string(tris.size() / 3) + " triangles" : bad);

		const float step = 0.05f;
		double polygonArea = 0.0;
		const double expected = BuildableArea(map, polygon, step, polygonArea);
		const double tolerance = Perimeter(polygon) * step * 2.0 + 0.5; // 细网格估算在边界和坡地轮廓上的误差
		run.Check(fabs(area - expected) <= tolerance, label + ": ground area equals the buildable part of the polygon",
			"ground " + to_string(area) + ", buildable " + to_string(expected) + ", polygon " + to_string(polygonArea) + ", tolerance " + to_string(tolerance));
		if (polygonArea - expected > 1.0) skippedUnbuildable++;

		// 侧壁：每段都把铺了地面的一侧(往法线反方向挪一点)和没铺的一侧(往法线方向挪一点)分开，高度是铺了的那一侧格子的高度。
		// 整块都可建设时，侧壁就是多边形的一圈，总长=周长；有没铺的部分时比周长长(多出没铺那块的一圈)。
		auto isGround = [&](float x, float y, float z) {
			const int ex = static_cast<int>(floorf(x)), ey = static_cast<int>(floorf(y));
			return PointInPolygon(polygon, x, y) && DistanceToPolygonBoundary(polygon, x, y) > 1e-4f && map.IsConstruction(ex, ey) && fabsf(map.GetHeight(ex, ey) - z) < 1e-5f;
		};
		string wallBad;
		double wallLength = 0.0;
		for (size_t w = 0; w + 6 < walls.size(); w += 7) {
			const float x0 = walls[w], y0 = walls[w + 1], x1 = walls[w + 2], y1 = walls[w + 3], z = walls[w + 4], nx = walls[w + 5], ny = walls[w + 6];
			wallLength += hypot(double(x1) - x0, double(y1) - y0);
			if (fabsf(hypotf(nx, ny) - 1.f) > 1e-3f || fabsf(nx * (x1 - x0) + ny * (y1 - y0)) > 1e-4f) { if (wallBad.empty()) wallBad = "wall " + to_string(w / 7) + " normal is not a unit vector perpendicular to it"; continue; }
			const float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f, e = 2e-3f;
			if (!isGround(mx - nx * e, my - ny * e, z) && wallBad.empty()) wallBad = "wall " + to_string(w / 7) + " does not have ground on its inner side";
			if (isGround(mx + nx * e, my + ny * e, z) && wallBad.empty()) wallBad = "wall " + to_string(w / 7) + " has ground on its outer side";
		}
		run.Check(wallBad.empty() && !walls.empty(), label + ": every side wall separates the ground from where there is none, facing out", wallBad.empty() ? to_string(walls.size() / 7) + " walls" : wallBad);
		const double perimeter = Perimeter(polygon);
		if (polygonArea - expected <= 1.0) {
			run.Check(fabs(wallLength - perimeter) < 1e-3 * perimeter, label + ": a fully buildable green's side walls run once around the polygon", "walls " + to_string(wallLength) + " vs perimeter " + to_string(perimeter));
		}
		else {
			run.Check(wallLength > perimeter * 0.5, label + ": a green with an unbuildable part still has side walls around its ground", "walls " + to_string(wallLength) + " vs perimeter " + to_string(perimeter));
		}
	}

	void CheckSaveRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		string error;
		Map* loaded = MapSaveCodec::Load(archive, error);
		run.Check(loaded != nullptr, "map with green ground loads back", error);
		if (!loaded) return;
		const auto& a = world.map->GetGreens();
		const auto& b = loaded->GetGreens();
		bool same = a.size() == b.size();
		for (size_t i = 0; same && i < a.size(); i++) {
			same = a[i]->GetGroundMaterialPath() == b[i]->GetGroundMaterialPath() && a[i]->GetGroundRotation() == b[i]->GetGroundRotation()
				&& a[i]->GetEdgeGaps().size() == b[i]->GetEdgeGaps().size();
			for (size_t e = 0; same && e < a[i]->GetEdgeGaps().size(); e++) {
				const auto& sa = a[i]->GetEdgeGaps()[e];
				const auto& sb = b[i]->GetEdgeGaps()[e];
				same = sa.size() == sb.size();
				for (size_t k = 0; same && k < sa.size(); k++) same = sa[k].t0 == sb[k].t0 && sa[k].t1 == sb[k].t1 && sa[k].material == sb[k].material;
			}
			// 地面不进存档，读档后现算，结果要一样。
			vector<float> xa, xb;
			vector<int> ta, tb;
			world.map->BuildGreenGround(a[i], xa, ta);
			loaded->BuildGreenGround(b[i], xb, tb);
			same = same && xa == xb && ta == tb;
		}
		run.Check(same, "green edge segments, ground material/rotation and the rebuilt ground survive the save round trip");
	}
}

void GreenGroundSuiteBody(TestWorld& world, const TestOptions& options) {
	(void)options;
	TestRun& run = TestRun::Get();
	const Map& map = *world.map;
	int usedAdjacent = 0, skippedUnbuildable = 0, usedDefault = 0, index = 0;
	for (const Green* green : map.GetGreens()) {
		if (green) CheckGreen(map, green, index, usedAdjacent, skippedUnbuildable, usedDefault);
		index++;
	}
	run.Metric("green_ground greens", static_cast<double>(map.GetGreens().size()), "");
	run.Metric("green_ground greens using an adjacent gap material", static_cast<double>(usedAdjacent), "");
	run.Metric("green_ground greens using the mod's default material", static_cast<double>(usedDefault), "");
	run.Metric("green_ground edge segments with a material", static_cast<double>(materialSegments), "");
	run.Check(usedAdjacent > 0, "the fixture has a green whose ground follows an adjacent building's gap material", to_string(usedAdjacent));
	run.Check(skippedUnbuildable > 0, "the fixture has a green whose unbuildable part gets no ground", to_string(skippedUnbuildable));
	run.Check(usedDefault > 0, "the fixture has a green with no adjacent material that still gets ground (mod default)", to_string(usedDefault));
	CheckSaveRoundTrip(world);
}

void RunGreenGroundSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("green_ground", 0, options.selfCommand + " --suite green_ground");
	const filesystem::path samples = filesystem::path(options.sourceRoot).parent_path() / "Tools" / "MapEditor" / "samples";
	const filesystem::path roadnet = samples / "green_ground.roadnet", terrain = samples / "green_ground.terrain";
	if (!filesystem::exists(roadnet) || !filesystem::exists(terrain)) {
		run.Check(false, "green_ground map files exist", roadnet.string() + " / " + terrain.string());
		return;
	}
	JsonValue root;
	{
		ifstream in(options.configPath);
		JsonReader reader;
		if (!in || !reader.Parse(in, root)) {
			run.Check(false, "read base config", options.configPath);
			return;
		}
	}
	JsonValue roadnets(DATA_ARRAY), terrains(DATA_ARRAY);
	roadnets.append(JsonValue("roadnet_file --path=" + roadnet.generic_string()));
	terrains.append(JsonValue("terrain_file --path=" + terrain.generic_string()));
	root["roadnet_mods"] = roadnets;
	root["terrain_mods"] = terrains;
	error_code ec;
	const filesystem::path dir = filesystem::path(options.outDir) / "child";
	filesystem::create_directories(dir, ec);
	const filesystem::path derived = dir / "config_green_ground.json";
	{
		ofstream out(derived, ios::binary);
		StyledWriter writer;
		out << writer.Write(root);
	}
	TestOptions copy = options;
	copy.configPath = derived.string();
	copy.seeds = { options.EffectiveSeeds().front() }; // 路网/地形来自固定夹具，一个种子就够
	RunSuiteInChildren(copy, "green_ground", 256);
}
