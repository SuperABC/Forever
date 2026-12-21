#include "polygon.h"

#include <algorithm>
#include <cmath>


using namespace std;

namespace {
	constexpr double kEps = 1e-9;
	// 点落在边界上的容差(地图单位，1=10m)，0.0001=1mm。
	constexpr double kBoundaryTol = 1e-4;

	inline int VertexCount(const vector<float>& xy) { return static_cast<int>(xy.size() / 2); }

	inline double Cross(double ax, double ay, double bx, double by) { return ax * by - ay * bx; }

	// 点p相对有向线段a->b的方向：>0 / <0 / 0。
	inline int Orient(double ax, double ay, double bx, double by, double px, double py) {
		double c = Cross(bx - ax, by - ay, px - ax, py - ay);
		if (c > kEps) return 1;
		if (c < -kEps) return -1;
		return 0;
	}

	// 共线时p是否落在线段a-b的包围盒内。
	inline bool OnSegmentBox(double ax, double ay, double bx, double by, double px, double py) {
		return min(ax, bx) - kEps <= px && px <= max(ax, bx) + kEps
			&& min(ay, by) - kEps <= py && py <= max(ay, by) + kEps;
	}
}

float PolygonSignedArea(const vector<float>& xy) {
	int n = VertexCount(xy);
	double sum = 0.0;
	for (int i = 0; i < n; i++) {
		int j = (i + 1) % n;
		sum += static_cast<double>(xy[2 * i]) * xy[2 * j + 1] - static_cast<double>(xy[2 * j]) * xy[2 * i + 1];
	}
	return static_cast<float>(sum * 0.5);
}

bool EnsurePositiveArea(vector<float>& xy) {
	if (PolygonSignedArea(xy) >= 0.f) return false;
	int n = VertexCount(xy);
	for (int i = 0, j = n - 1; i < j; i++, j--) {
		swap(xy[2 * i], xy[2 * j]);
		swap(xy[2 * i + 1], xy[2 * j + 1]);
	}
	return true;
}

void PolygonBounds(const vector<float>& xy, float& minX, float& minY, float& maxX, float& maxY) {
	int n = VertexCount(xy);
	if (n == 0) {
		minX = minY = maxX = maxY = 0.f;
		return;
	}
	minX = maxX = xy[0];
	minY = maxY = xy[1];
	for (int i = 1; i < n; i++) {
		minX = min(minX, xy[2 * i]);
		maxX = max(maxX, xy[2 * i]);
		minY = min(minY, xy[2 * i + 1]);
		maxY = max(maxY, xy[2 * i + 1]);
	}
}

float ClosestPointOnSegment(float ax, float ay, float bx, float by, float px, float py, float& cx, float& cy) {
	double dx = static_cast<double>(bx) - ax, dy = static_cast<double>(by) - ay;
	double len2 = dx * dx + dy * dy;
	double t = 0.0;
	if (len2 > kEps) {
		t = ((static_cast<double>(px) - ax) * dx + (static_cast<double>(py) - ay) * dy) / len2;
		t = max(0.0, min(1.0, t));
	}
	cx = static_cast<float>(ax + dx * t);
	cy = static_cast<float>(ay + dy * t);
	double ex = static_cast<double>(px) - cx, ey = static_cast<double>(py) - cy;
	return static_cast<float>(sqrt(ex * ex + ey * ey));
}

float DistanceToPolygonBoundary(const vector<float>& xy, float x, float y) {
	int n = VertexCount(xy);
	float best = 1e30f;
	for (int i = 0; i < n; i++) {
		int j = (i + 1) % n;
		float cx, cy;
		best = min(best, ClosestPointOnSegment(xy[2 * i], xy[2 * i + 1], xy[2 * j], xy[2 * j + 1], x, y, cx, cy));
	}
	return best;
}

static bool RayCastInside(const vector<float>& xy, double x, double y) {
	int n = VertexCount(xy);
	bool inside = false;
	for (int i = 0, j = n - 1; i < n; j = i++) {
		double xi = xy[2 * i], yi = xy[2 * i + 1], xj = xy[2 * j], yj = xy[2 * j + 1];
		if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) inside = !inside;
	}
	return inside;
}

bool PointInPolygon(const vector<float>& xy, float x, float y) {
	if (VertexCount(xy) < 3) return false;
	if (DistanceToPolygonBoundary(xy, x, y) <= kBoundaryTol) return true;
	return RayCastInside(xy, x, y);
}

float SignedDistanceToPolygon(const vector<float>& xy, float x, float y) {
	float d = DistanceToPolygonBoundary(xy, x, y);
	return RayCastInside(xy, x, y) ? d : -d;
}

bool SegmentsIntersect(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
	int o1 = Orient(ax, ay, bx, by, cx, cy);
	int o2 = Orient(ax, ay, bx, by, dx, dy);
	int o3 = Orient(cx, cy, dx, dy, ax, ay);
	int o4 = Orient(cx, cy, dx, dy, bx, by);
	if (o1 != o2 && o3 != o4) return true;
	if (o1 == 0 && OnSegmentBox(ax, ay, bx, by, cx, cy)) return true;
	if (o2 == 0 && OnSegmentBox(ax, ay, bx, by, dx, dy)) return true;
	if (o3 == 0 && OnSegmentBox(cx, cy, dx, dy, ax, ay)) return true;
	if (o4 == 0 && OnSegmentBox(cx, cy, dx, dy, bx, by)) return true;
	return false;
}

bool SegmentInsidePolygon(const vector<float>& xy, float x0, float y0, float x1, float y1) {
	int n = VertexCount(xy);
	if (n < 3) return false;
	double dx = static_cast<double>(x1) - x0, dy = static_cast<double>(y1) - y0;
	double len2 = dx * dx + dy * dy;
	if (len2 < kEps) return PointInPolygon(xy, x0, y0);

	// 线段与每条边的交点参数t(沿线段0..1)；共线重叠时取边端点在线段上的投影。
	vector<double> ts = { 0.0, 1.0 };
	for (int i = 0; i < n; i++) {
		int j = (i + 1) % n;
		double ex = xy[2 * j] - static_cast<double>(xy[2 * i]);
		double ey = xy[2 * j + 1] - static_cast<double>(xy[2 * i + 1]);
		double denom = Cross(dx, dy, ex, ey);
		double fx = xy[2 * i] - static_cast<double>(x0), fy = xy[2 * i + 1] - static_cast<double>(y0);
		if (fabs(denom) < kEps) {
			// 平行：共线才可能重叠，把边的两个端点投影到线段上。
			if (fabs(Cross(dx, dy, fx, fy)) / sqrt(len2) > kBoundaryTol) continue;
			for (int k : { i, j }) {
				double t = ((xy[2 * k] - static_cast<double>(x0)) * dx + (xy[2 * k + 1] - static_cast<double>(y0)) * dy) / len2;
				if (t > 0.0 && t < 1.0) ts.push_back(t);
			}
			continue;
		}
		double t = Cross(fx, fy, ex, ey) / denom;
		double u = Cross(fx, fy, dx, dy) / denom;
		if (t > 0.0 && t < 1.0 && u >= -1e-7 && u <= 1.0 + 1e-7) ts.push_back(t);
	}
	sort(ts.begin(), ts.end());
	for (size_t i = 0; i + 1 < ts.size(); i++) {
		if (ts[i + 1] - ts[i] < 1e-7) continue;
		double tm = (ts[i] + ts[i + 1]) * 0.5;
		if (!PointInPolygon(xy, static_cast<float>(x0 + dx * tm), static_cast<float>(y0 + dy * tm))) return false;
	}
	return true;
}

bool PolygonSelfIntersects(const vector<float>& xy) {
	int n = VertexCount(xy);
	if (n < 4) return false;
	for (int i = 0; i < n; i++) {
		int i2 = (i + 1) % n;
		for (int j = i + 2; j < n; j++) {
			if (i == 0 && j == n - 1) continue; // 首尾边相邻
			int j2 = (j + 1) % n;
			if (SegmentsIntersect(xy[2 * i], xy[2 * i + 1], xy[2 * i2], xy[2 * i2 + 1],
				xy[2 * j], xy[2 * j + 1], xy[2 * j2], xy[2 * j2 + 1])) return true;
		}
	}
	return false;
}

namespace {
	// 三角化的工作顶点：坐标(double) + 在输入里的顶点序号。
	struct TriVertex {
		double x, y;
		int index;
	};

	// 两点距离小于它当作重合(地图单位，1e-6=0.01mm)。
	constexpr double kDuplicateTol = 1e-6;
	// 剖分前：三点夹角的sin小于它当作共线(含折返尖刺a→b→a)，去掉中间那个点。输入是float，真正共线的点算出来的sin
	// 本来就有1e-6量级的误差；去掉的面积不超过0.5·|ab|·|bc|·1e-5，宽度不到1mm。
	constexpr double kInputCollinearSin = 1e-5;
	// 剖分中：切掉耳朵后两边的点只在真正共线时才去掉(避免切出面积为0的三角形)。这里不能用上面那个宽松的值：
	// 已经切出去的三角形用到了这个点，再按"几乎共线"删掉它，剩下的部分会和已切出的三角形有一条细缝重叠。
	constexpr double kClipCollinearSin = 1e-9;

	bool NearlyCollinear(const TriVertex& a, const TriVertex& b, const TriVertex& c, double sinTol) {
		double abx = b.x - a.x, aby = b.y - a.y, bcx = c.x - b.x, bcy = c.y - b.y;
		double la = sqrt(abx * abx + aby * aby), lb = sqrt(bcx * bcx + bcy * bcy);
		if (la < kDuplicateTol || lb < kDuplicateTol) return true;
		return fabs(Cross(abx, aby, bcx, bcy)) <= sinTol * la * lb;
	}

	// 反复去掉重合点和共线点，直到没有为止(可能剩不到3个点)。
	void PruneCollinear(vector<TriVertex>& v, double sinTol) {
		bool changed = true;
		while (changed && v.size() >= 3) {
			changed = false;
			for (size_t k = 0; k < v.size() && v.size() >= 3;) {
				size_t m = v.size();
				if (NearlyCollinear(v[(k + m - 1) % m], v[k], v[(k + 1) % m], sinTol)) {
					v.erase(v.begin() + k);
					changed = true;
				}
				else k++;
			}
		}
	}

	inline bool SamePoint(const TriVertex& p, const TriVertex& q) {
		return fabs(p.x - q.x) <= kDuplicateTol && fabs(p.y - q.y) <= kDuplicateTol;
	}

	// 以v[k]为耳尖的三角形(v[k-1], v[k], v[k+1])里(含边上)有几个别的顶点。sign=多边形绕向(+1/-1)。
	// 和三角形顶点重合的点(多边形在同一点相碰)不算。limit>0时数到limit就停。
	int EarBlockers(const vector<TriVertex>& v, size_t k, double sign, int limit) {
		size_t m = v.size();
		const TriVertex& a = v[(k + m - 1) % m];
		const TriVertex& b = v[k];
		const TriVertex& c = v[(k + 1) % m];
		int count = 0;
		for (size_t q = 0; q < m; q++) {
			if (q == k || q == (k + 1) % m || q == (k + m - 1) % m) continue;
			const TriVertex& p = v[q];
			if (SamePoint(p, a) || SamePoint(p, b) || SamePoint(p, c)) continue;
			double d1 = Cross(b.x - a.x, b.y - a.y, p.x - a.x, p.y - a.y) * sign;
			double d2 = Cross(c.x - b.x, c.y - b.y, p.x - b.x, p.y - b.y) * sign;
			double d3 = Cross(a.x - c.x, a.y - c.y, p.x - c.x, p.y - c.y) * sign;
			if (d1 >= -kEps && d2 >= -kEps && d3 >= -kEps) {
				count++;
				if (limit > 0 && count >= limit) return count;
			}
		}
		return count;
	}
}

bool TriangulatePolygon(const vector<float>& xy, vector<int>& triangles) {
	triangles.clear();
	int n = VertexCount(xy);
	if (n < 3) return false;
	double area = PolygonSignedArea(xy);
	if (fabs(area) < kEps) return false;
	const double sign = area > 0.0 ? 1.0 : -1.0;

	vector<TriVertex> v;
	v.reserve(n);
	for (int i = 0; i < n; i++) v.push_back({ static_cast<double>(xy[2 * i]), static_cast<double>(xy[2 * i + 1]), i });
	PruneCollinear(v, kInputCollinearSin);

	// 输出的三角形统一成和"规整后的多边形"同向(有符号面积>0)：输入是反向的就把每个三角形的后两个点对调。
	auto emit = [&](const TriVertex& a, const TriVertex& b, const TriVertex& c) {
		triangles.push_back(a.index);
		if (sign > 0.0) { triangles.push_back(b.index); triangles.push_back(c.index); }
		else { triangles.push_back(c.index); triangles.push_back(b.index); }
	};

	size_t start = 0;
	while (v.size() > 3) {
		size_t m = v.size(), ear = m;
		// 从上一次切掉的位置接着找，三角形不会都挤成一个扇形。
		for (size_t step = 0; step < m && ear == m; step++) {
			size_t k = (start + step) % m;
			const TriVertex& a = v[(k + m - 1) % m];
			const TriVertex& b = v[k];
			const TriVertex& c = v[(k + 1) % m];
			if (Cross(b.x - a.x, b.y - a.y, c.x - a.x, c.y - a.y) * sign <= kEps) continue; // 凹角，不是耳朵
			if (EarBlockers(v, k, sign, 1) == 0) ear = k;
		}
		if (ear == m) {
			// 数值误差兜底(严格的简单多边形总有耳朵，走到这里多半是几乎相碰的顶点)：取被挡住最少的凸角硬切，
			// 一样多时取三角形面积大的。连凸角都没有才算失败。
			int bestBlock = -1;
			double bestArea = 0.0;
			for (size_t k = 0; k < m; k++) {
				const TriVertex& a = v[(k + m - 1) % m];
				const TriVertex& b = v[k];
				const TriVertex& c = v[(k + 1) % m];
				double cr = Cross(b.x - a.x, b.y - a.y, c.x - a.x, c.y - a.y) * sign;
				if (cr <= kEps) continue;
				int block = EarBlockers(v, k, sign, 0);
				if (bestBlock < 0 || block < bestBlock || (block == bestBlock && cr > bestArea)) { bestBlock = block; bestArea = cr; ear = k; }
			}
			if (ear == m) {
				triangles.clear();
				return false;
			}
		}
		emit(v[(ear + m - 1) % m], v[ear], v[(ear + 1) % m]);
		v.erase(v.begin() + ear);
		start = ear % v.size();
		PruneCollinear(v, kClipCollinearSin); // 切掉耳朵后，耳朵两边的点可能变成共线
	}
	if (v.size() == 3) emit(v[0], v[1], v[2]);
	return !triangles.empty();
}

bool ClipConvexToRect(const vector<float>& xy, float x0, float y0, float x1, float y1, vector<float>& out) {
	out.clear();
	int n = VertexCount(xy);
	if (n < 3 || x1 <= x0 || y1 <= y0) return false;
	vector<pair<double, double>> poly, next;
	poly.reserve(n + 4);
	for (int i = 0; i < n; i++) poly.emplace_back(xy[2 * i], xy[2 * i + 1]);
	// 依次用4个半平面裁(Sutherland-Hodgman)。axis=0看x、1看y；keepAbove=保留 >= bound 的一侧。
	auto clip = [&](int axis, double bound, bool keepAbove) {
		next.clear();
		size_t m = poly.size();
		for (size_t i = 0; i < m; i++) {
			const auto& p = poly[i];
			const auto& q = poly[(i + 1) % m];
			double vp = axis == 0 ? p.first : p.second, vq = axis == 0 ? q.first : q.second;
			bool inP = keepAbove ? vp >= bound : vp <= bound, inQ = keepAbove ? vq >= bound : vq <= bound;
			if (inP) next.push_back(p);
			if (inP != inQ) {
				double t = (bound - vp) / (vq - vp);
				if (axis == 0) next.emplace_back(bound, p.second + (q.second - p.second) * t);
				else next.emplace_back(p.first + (q.first - p.first) * t, bound);
			}
		}
		poly.swap(next);
	};
	clip(0, x0, true);
	if (poly.size() >= 3) clip(0, x1, false);
	if (poly.size() >= 3) clip(1, y0, true);
	if (poly.size() >= 3) clip(1, y1, false);
	// 去掉相邻重合点(顶点正好落在裁剪线上时会出现)
	next.clear();
	for (const auto& p : poly) {
		if (!next.empty() && fabs(next.back().first - p.first) <= kDuplicateTol && fabs(next.back().second - p.second) <= kDuplicateTol) continue;
		next.push_back(p);
	}
	while (next.size() > 1 && fabs(next.back().first - next.front().first) <= kDuplicateTol && fabs(next.back().second - next.front().second) <= kDuplicateTol) next.pop_back();
	// 去掉共线的点(三角形的顶点正好落在裁剪线上时会出现)：调用方按扇形拆三角形，共线点会拆出面积为0的三角形。
	for (size_t k = 0; next.size() >= 3 && k < next.size();) {
		const size_t m = next.size();
		const auto& a = next[(k + m - 1) % m];
		const auto& b = next[k];
		const auto& c = next[(k + 1) % m];
		const double abx = b.first - a.first, aby = b.second - a.second, bcx = c.first - b.first, bcy = c.second - b.second;
		if (fabs(Cross(abx, aby, bcx, bcy)) <= 1e-9 * sqrt((abx * abx + aby * aby) * (bcx * bcx + bcy * bcy))) next.erase(next.begin() + k);
		else k++;
	}
	if (next.size() < 3) return false;
	for (const auto& p : next) { out.push_back(static_cast<float>(p.first)); out.push_back(static_cast<float>(p.second)); }
	if (fabs(PolygonSignedArea(out)) <= kEps) { out.clear(); return false; }
	return true;
}
