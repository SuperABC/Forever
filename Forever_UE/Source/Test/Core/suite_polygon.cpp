#include "suites.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "test_framework.h"

#include "common/json.h"
#include "map/polygon.h"

using namespace std;

// polygon套件：Dependence/map/polygon的三角剖分(TriangulatePolygon)和凸多边形裁剪(ClipConvexToRect)。纯函数，不建世界，在本进程里直接跑。
//   形状：手写的凸/L/U/梳子/螺旋/锯齿/共线点/重复点/折返尖刺/极细长条；固定种子随机生成的星形、直角阶梯、边上插共线点的星形；
//   Tools/MapEditor/samples/fill_polygons.json 里编辑器"填充"在真实地图上填出来的多边形(tests/make_fill_polygons.js 生成)。
//   每个形状顺时针、逆时针各剖一遍，检查：剖分成功；三角形面积和=多边形面积；每个三角形面积>0(统一成和规整后的多边形同向)；
//   重心在多边形内；三角形两两内部不重叠(任意两条边不严格相交)；下标都是原多边形的顶点。
//   裁剪：三角形/凸多边形和矩形求交的面积和逐格累加的面积一致，结果都在矩形内。

namespace {
	using Shape = pair<string, vector<float>>;

	double TriangleArea(const vector<float>& xy, int a, int b, int c) {
		return 0.5 * ((double(xy[2 * b]) - xy[2 * a]) * (double(xy[2 * c + 1]) - xy[2 * a + 1])
			- (double(xy[2 * c]) - xy[2 * a]) * (double(xy[2 * b + 1]) - xy[2 * a + 1]));
	}

	// 两条线段严格相交(交点在两条线段的内部，不含端点接触和共线)。
	bool SegmentsCrossStrictly(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy) {
		auto cross = [](double ux, double uy, double vx, double vy) { return ux * vy - uy * vx; };
		const double d1 = cross(bx - ax, by - ay, cx - ax, cy - ay), d2 = cross(bx - ax, by - ay, dx - ax, dy - ay);
		const double d3 = cross(dx - cx, dy - cy, ax - cx, ay - cy), d4 = cross(dx - cx, dy - cy, bx - cx, by - cy);
		const double eps = 1e-9;
		return ((d1 > eps && d2 < -eps) || (d1 < -eps && d2 > eps)) && ((d3 > eps && d4 < -eps) || (d3 < -eps && d4 > eps));
	}

	vector<float> Reversed(const vector<float>& xy) {
		vector<float> out;
		for (int i = static_cast<int>(xy.size() / 2) - 1; i >= 0; i--) { out.push_back(xy[2 * i]); out.push_back(xy[2 * i + 1]); }
		return out;
	}

	// 剖分一个形状并检查，不通过返回原因(空串=通过)。
	string CheckTriangulation(const vector<float>& xy, int& triangleCount) {
		vector<int> t;
		triangleCount = 0;
		if (!TriangulatePolygon(xy, t)) return "TriangulatePolygon returned false";
		if (t.empty() || t.size() % 3 != 0) return "triangle list size " + to_string(t.size());
		const int n = static_cast<int>(xy.size() / 2);
		triangleCount = static_cast<int>(t.size() / 3);
		const double polygonArea = fabs(PolygonSignedArea(xy));
		double sum = 0.0;
		for (size_t i = 0; i < t.size(); i += 3) {
			for (int k = 0; k < 3; k++) if (t[i + k] < 0 || t[i + k] >= n) return "index out of range";
			const double area = TriangleArea(xy, t[i], t[i + 1], t[i + 2]);
			if (area <= 0.0) return "triangle " + to_string(i / 3) + " has area " + to_string(area);
			sum += area;
			const float cx = (xy[2 * t[i]] + xy[2 * t[i + 1]] + xy[2 * t[i + 2]]) / 3.f;
			const float cy = (xy[2 * t[i] + 1] + xy[2 * t[i + 1] + 1] + xy[2 * t[i + 2] + 1]) / 3.f;
			if (!PointInPolygon(xy, cx, cy)) return "centroid of triangle " + to_string(i / 3) + " is outside the polygon";
		}
		if (fabs(sum - polygonArea) > 1e-4 * polygonArea + 1e-6) return "area sum " + to_string(sum) + " vs polygon " + to_string(polygonArea);
		for (size_t i = 0; i < t.size(); i += 3) {
			for (size_t j = i + 3; j < t.size(); j += 3) {
				for (int e = 0; e < 3; e++) {
					for (int f = 0; f < 3; f++) {
						const int a = t[i + e], b = t[i + (e + 1) % 3], c = t[j + f], d = t[j + (f + 1) % 3];
						if (SegmentsCrossStrictly(xy[2 * a], xy[2 * a + 1], xy[2 * b], xy[2 * b + 1], xy[2 * c], xy[2 * c + 1], xy[2 * d], xy[2 * d + 1])) {
							return "triangles " + to_string(i / 3) + " and " + to_string(j / 3) + " overlap";
						}
					}
				}
			}
		}
		return "";
	}

	vector<Shape> HandShapes() {
		vector<Shape> shapes;
		shapes.push_back({ "square", { 0, 0, 10, 0, 10, 10, 0, 10 } });
		shapes.push_back({ "triangle", { 0, 0, 10, 0, 3, 7 } });
		shapes.push_back({ "convex octagon", { 3, 0, 7, 0, 10, 3, 10, 7, 7, 10, 3, 10, 0, 7, 0, 3 } });
		shapes.push_back({ "L", { 0, 0, 20, 0, 20, 10, 10, 10, 10, 30, 0, 30 } });
		shapes.push_back({ "U", { 0, 0, 9, 0, 9, 9, 6, 9, 6, 3, 3, 3, 3, 9, 0, 9 } });
		shapes.push_back({ "hallway", { 0, 0, 30, 0, 30, 60, 26, 60, 26, 30, 0, 30 } });
		shapes.push_back({ "collinear points", { 0, 0, 5, 0, 10, 0, 10, 5, 10, 10, 5, 10, 0, 10, 0, 5 } });
		shapes.push_back({ "duplicate points", { 0, 0, 10, 0, 10, 0, 10, 10, 0, 10, 0, 10 } });
		shapes.push_back({ "spike", { 0, 0, 10, 0, 10, 5, 15, 5, 10, 5, 10, 10, 0, 10 } });
		shapes.push_back({ "thin strip", { 0, 0, 100, 0, 100, 0.01f, 0, 0.01f } });
		shapes.push_back({ "far from origin", { 1000, 1000, 1010, 1000, 1010, 1003, 1003, 1003, 1003, 1010, 1000, 1010 } });
		{ // 梳子：底座 + 12 根齿
			vector<float> c = { 0, 0, 24, 0 };
			for (int i = 11; i >= 0; i--) {
				const float x = 2.f * i;
				c.insert(c.end(), { x + 2, 10, x + 1, 10, x + 1, 1, x, 1 });
			}
			c.resize(c.size() - 2);
			c.insert(c.end(), { 0, 10 });
			shapes.push_back({ "comb", c });
		}
		{ // 螺旋带
			vector<float> outer, inner;
			for (int i = 0; i < 40; i++) {
				const double a = i * 0.35, r = 2 + i * 0.4;
				outer.push_back(float(r * cos(a))); outer.push_back(float(r * sin(a)));
				inner.push_back(float((r - 1) * cos(a))); inner.push_back(float((r - 1) * sin(a)));
			}
			vector<float> s = outer;
			for (int i = 39; i >= 0; i--) { s.push_back(inner[2 * i]); s.push_back(inner[2 * i + 1]); }
			shapes.push_back({ "spiral", s });
		}
		{ // 锯齿
			vector<float> s = { 0, 0 };
			for (int i = 0; i < 20; i++) { s.push_back(i + 0.5f); s.push_back(i % 2 ? 1.f : 6.f); s.push_back(i + 1.f); s.push_back(0); }
			s.insert(s.end(), { 20, -5, 0, -5 });
			shapes.push_back({ "saw", s });
		}
		return shapes;
	}

	vector<Shape> RandomShapes(unsigned seed) {
		vector<Shape> shapes, stars;
		mt19937 rng(seed);
		uniform_real_distribution<double> unit(0.0, 1.0);
		for (int k = 0; k < 400; k++) { // 星形：围着中心按角度排好的随机半径点
			const int n = 3 + static_cast<int>(unit(rng) * 80);
			vector<double> angles;
			for (int i = 0; i < n; i++) angles.push_back(unit(rng) * 6.283185307);
			sort(angles.begin(), angles.end());
			vector<float> s;
			for (double a : angles) {
				const double r = 1 + unit(rng) * 50;
				s.push_back(float(100 + r * cos(a)));
				s.push_back(float(100 + r * sin(a)));
			}
			if (PolygonSelfIntersects(s)) continue;
			stars.push_back({ "star " + to_string(k), s });
		}
		for (int k = 0; k < 200; k++) { // 直角阶梯：沿x走台阶，再沿顶边回来
			const int n = 2 + static_cast<int>(unit(rng) * 30);
			vector<float> s = { 0, 0 };
			double x = 0, y = 0;
			for (int i = 0; i < n; i++) {
				x += 0.5 + unit(rng) * 5;
				s.push_back(float(x)); s.push_back(float(y));
				y += (unit(rng) - 0.5) * 8;
				s.push_back(float(x)); s.push_back(float(y));
			}
			s.insert(s.end(), { float(x), 80.f, 0.f, 80.f });
			if (PolygonSelfIntersects(s)) continue;
			shapes.push_back({ "stair " + to_string(k), s });
		}
		for (size_t k = 0; k < 100 && k < stars.size(); k++) { // 星形每条边上插一个共线点
			const vector<float>& base = stars[k].second;
			const int n = static_cast<int>(base.size() / 2);
			vector<float> s;
			for (int i = 0; i < n; i++) {
				const int j = (i + 1) % n;
				const double f = unit(rng);
				s.push_back(base[2 * i]); s.push_back(base[2 * i + 1]);
				s.push_back(float(base[2 * i] + (base[2 * j] - base[2 * i]) * f));
				s.push_back(float(base[2 * i + 1] + (base[2 * j + 1] - base[2 * i + 1]) * f));
			}
			shapes.push_back({ stars[k].first + " with collinear points", s });
		}
		shapes.insert(shapes.end(), stars.begin(), stars.end());
		return shapes;
	}

	vector<Shape> FillShapes(const filesystem::path& file, string& error) {
		vector<Shape> shapes;
		ifstream in(file);
		JsonValue root;
		JsonReader reader;
		if (!in || !reader.Parse(in, root) || !root.IsArray()) { error = "cannot read " + file.string(); return shapes; }
		for (unsigned int i = 0; i < root.size(); i++) {
			vector<float> xy;
			for (unsigned int k = 0; k < root[i].size(); k++) { xy.push_back(root[i][k][0].AsFloat()); xy.push_back(root[i][k][1].AsFloat()); }
			shapes.push_back({ "fill polygon " + to_string(i), xy });
		}
		return shapes;
	}

	// 一组形状：顺/逆时针各剖一遍，全部通过才算过；不过时报第一个失败的形状和原因。
	void CheckShapes(const string& group, const vector<Shape>& shapes) {
		TestRun& run = TestRun::Get();
		int failed = 0, triangles = 0;
		string first;
		for (const Shape& shape : shapes) {
			for (int flip = 0; flip < 2; flip++) {
				int count = 0;
				const string why = CheckTriangulation(flip ? Reversed(shape.second) : shape.second, count);
				triangles += count;
				if (why.empty()) continue;
				failed++;
				if (first.empty()) first = shape.first + (flip ? " (clockwise)" : "") + ": " + why;
			}
		}
		run.Metric("polygon " + group + " shapes", static_cast<double>(shapes.size()), "");
		run.Metric("polygon " + group + " triangles", static_cast<double>(triangles), "");
		run.Check(failed == 0, "every " + group + " shape triangulates into non-overlapping, same-orientation triangles that sum to its area",
			to_string(failed) + "/" + to_string(shapes.size() * 2) + " failed" + (first.empty() ? string() : "; first: " + first));
	}

	void CheckClip() {
		TestRun& run = TestRun::Get();
		vector<float> out;
		const vector<float> tri = { 0, 0, 10, 0, 0, 10 };
		run.Check(ClipConvexToRect(tri, 2, 2, 20, 20, out) && fabsf(fabsf(PolygonSignedArea(out)) - 18.f) < 1e-4f,
			"triangle clipped by a rectangle keeps the overlapping area", to_string(PolygonSignedArea(out)));
		run.Check(!ClipConvexToRect(tri, 20, 20, 30, 30, out) && out.empty(), "a rectangle away from the triangle gives nothing");
		run.Check(!ClipConvexToRect(tri, 10, 0, 11, 1, out), "touching at a single point gives nothing");
		run.Check(ClipConvexToRect(Reversed(tri), 2, 2, 20, 20, out) && PolygonSignedArea(out) < 0.f, "clipping keeps the input orientation");
		run.Check(ClipConvexToRect(tri, -5, -5, 50, 50, out) && fabsf(fabsf(PolygonSignedArea(out)) - 50.f) < 1e-4f, "a rectangle covering the triangle returns the whole triangle");

		// 随机三角形切到单位格子上：逐格面积加起来=三角形面积，每块都在自己的格子里、是凸的同向多边形。
		mt19937 rng(7);
		uniform_real_distribution<double> unit(0.0, 1.0);
		int bad = 0;
		string first;
		for (int k = 0; k < 300; k++) {
			vector<float> t;
			for (int i = 0; i < 3; i++) { t.push_back(float(unit(rng) * 12)); t.push_back(float(unit(rng) * 12)); }
			const double area = fabs(PolygonSignedArea(t));
			if (area < 1e-3) continue;
			double sum = 0.0;
			bool inside = true;
			for (int y = 0; y < 12; y++) {
				for (int x = 0; x < 12; x++) {
					if (!ClipConvexToRect(t, float(x), float(y), float(x + 1), float(y + 1), out)) continue;
					sum += fabs(PolygonSignedArea(out));
					for (size_t i = 0; i < out.size(); i += 2) {
						if (out[i] < x - 1e-4f || out[i] > x + 1 + 1e-4f || out[i + 1] < y - 1e-4f || out[i + 1] > y + 1 + 1e-4f) inside = false;
					}
					if ((PolygonSignedArea(out) > 0.f) != (PolygonSignedArea(t) > 0.f)) inside = false;
				}
			}
			if (fabs(sum - area) > 1e-4 * area + 1e-5 || !inside) {
				bad++;
				if (first.empty()) first = "triangle " + to_string(k) + ": cells sum " + to_string(sum) + " vs " + to_string(area) + (inside ? "" : ", piece outside its cell or flipped");
			}
		}
		run.Check(bad == 0, "random triangles clipped cell by cell keep their area, every piece inside its cell with the same orientation", to_string(bad) + " bad" + (first.empty() ? string() : "; first: " + first));
	}
}

void RunPolygonSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("polygon", 0, options.selfCommand + " --suite polygon");
	CheckShapes("hand-written", HandShapes());
	CheckShapes("random", RandomShapes(12345));
	const filesystem::path file = filesystem::path(options.sourceRoot).parent_path() / "Tools" / "MapEditor" / "samples" / "fill_polygons.json";
	string error;
	const vector<Shape> fills = FillShapes(file, error);
	run.Check(error.empty() && !fills.empty(), "editor fill polygons are available", error.empty() ? file.string() : error);
	if (!fills.empty()) CheckShapes("editor fill", fills);
	CheckClip();
}
