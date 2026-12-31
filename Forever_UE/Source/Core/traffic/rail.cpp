#include "traffic/rail.h"

#include "traffic/route.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace std;

namespace {
	constexpr float kDegToRad = 3.14159265358979323846f / 180.f;
	// 选岔道时看候选路径离开节点这么远(地图单位)的点的方向，不看节点处的切线：站里分岔的S形变道在节点处和直线是相切的。
	constexpr float kSwitchProbe = 1.f;
	// 采样点间距(冲突检测)。
	constexpr float kConflictSample = 0.1f;
	// 两条路径的点高差超过这么多(地图单位)不算冲突(上下交叠的桥)。
	constexpr float kConflictHeight = 0.3f;
	// 比这还短的路径(地图单位，50厘米)是几何接缝(比如站端连接和正线之间差两三厘米的那一小段)，方向没有意义：当作顺接，不做往回折判断。
	constexpr float kSeamLength = 0.05f;
}

// ---- RailNetwork ----

void RailNetwork::Reset(int nodeCount) {
	pathFrom.clear();
	pathTo.clear();
	nodeEndpoints.assign(max(0, nodeCount), {});
}

void RailNetwork::AddPath(int pathIndex, int fromNode, int toNode) {
	if (pathIndex < 0) return;
	if (static_cast<int>(pathFrom.size()) <= pathIndex) {
		pathFrom.resize(pathIndex + 1, -1);
		pathTo.resize(pathIndex + 1, -1);
	}
	pathFrom[pathIndex] = fromNode;
	pathTo[pathIndex] = toNode;
	if (fromNode >= 0 && fromNode < static_cast<int>(nodeEndpoints.size())) nodeEndpoints[fromNode].push_back({ pathIndex, true });
	if (toNode >= 0 && toNode < static_cast<int>(nodeEndpoints.size())) nodeEndpoints[toNode].push_back({ pathIndex, false });
}

const TrackPath* RailNetwork::GetPath(int index) const {
	if (!paths || index < 0 || index >= static_cast<int>(paths->size())) return nullptr;
	return (*paths)[index].get();
}

int RailNetwork::PathCount() const { return paths ? static_cast<int>(paths->size()) : 0; }

float RailNetwork::PathLength(int index) const {
	const TrackPath* path = GetPath(index);
	return path ? path->length : 0.f;
}

void RailNetwork::Sample(int pathIndex, float arc, float& x, float& y, float& z, float& tx, float& ty) const {
	x = y = z = 0.f; tx = 1.f; ty = 0.f;
	const TrackPath* path = GetPath(pathIndex);
	if (!path) return;
	float yaw = 0.f, pitch = 0.f;
	path->Evaluate(max(0.f, min(arc, path->length)), x, y, z, yaw, pitch);
	tx = cosf(yaw * kDegToRad);
	ty = sinf(yaw * kDegToRad);
}

bool RailNetwork::ChooseNext(int path, bool atEnd, float hx, float hy, int preference, RailLink& outLink) const {
	if (path < 0 || path >= static_cast<int>(pathFrom.size())) return false;
	const int node = atEnd ? pathTo[path] : pathFrom[path];
	if (node < 0 || node >= static_cast<int>(nodeEndpoints.size())) return false;
	float hl = sqrtf(hx * hx + hy * hy);
	if (hl < 1e-6f) return false;
	hx /= hl; hy /= hl;
	// 地图坐标+X东+Y南，行进方向(hx,hy)的左手边是(hy,-hx)。
	const float lx = hy, ly = -hx;

	bool found = false;
	float bestSide = 0.f, bestDot = 0.f;
	for (const RailEndpoint& endpoint : nodeEndpoints[node]) {
		if (endpoint.path == path && endpoint.atStart == !atEnd) continue; // 来的那一端
		const float length = PathLength(endpoint.path);
		if (length <= 1e-5f) continue;
		float x0, y0, z0, x1, y1, z1, tx, ty;
		const float startArc = endpoint.atStart ? 0.f : length;
		const float probeArc = endpoint.atStart ? min(length, kSwitchProbe) : max(0.f, length - kSwitchProbe);
		Sample(endpoint.path, startArc, x0, y0, z0, tx, ty);
		Sample(endpoint.path, probeArc, x1, y1, z1, tx, ty);
		float dx = x1 - x0, dy = y1 - y0;
		float dl = sqrtf(dx * dx + dy * dy);
		if (dl < 1e-6f) {
			Sample(endpoint.path, startArc, x0, y0, z0, tx, ty);
			dx = endpoint.atStart ? tx : -tx;
			dy = endpoint.atStart ? ty : -ty;
			dl = 1.f;
		}
		dx /= dl; dy /= dl;
		const bool seam = length < kSeamLength;
		const float dot = seam ? 1.f : dx * hx + dy * hy;
		if (dot < -1e-3f) continue; // 往回折(夹角超过90度)
		const float side = seam ? 0.f : dx * lx + dy * ly; // >0偏左
		bool better = false;
		if (!found) better = true;
		else {
			const float score = preference < 0 ? side : -side;
			const float bestScore = preference < 0 ? bestSide : -bestSide;
			if (score > bestScore + 1e-4f) better = true;
			else if (fabsf(score - bestScore) <= 1e-4f && dot > bestDot) better = true;
		}
		if (better) {
			found = true;
			bestSide = side;
			bestDot = dot;
			outLink.path = endpoint.path;
			outLink.headForward = endpoint.atStart;
		}
	}
	return found;
}

// ---- RailBody ----

namespace {
	// 第i段里车身能用的长度(从靠车头那端量起)。
	float LinkAvailable(const RailNetwork& net, const RailState& state, size_t i) {
		const float length = net.PathLength(state.chain[i].path);
		if (i > 0) return length;
		return state.chain[0].headForward ? state.headArc : length - state.headArc;
	}

	float Coverage(const RailNetwork& net, const RailState& state) {
		float total = 0.f;
		for (size_t i = 0; i < state.chain.size(); i++) total += LinkAvailable(net, state, i);
		return total;
	}

	// 车尾那一端往外接一段(倒车或初次铺车身用)。失败返回false。
	bool ExtendTail(const RailNetwork& net, RailState& state, int preference) {
		if (state.chain.empty()) return false;
		const RailLink last = state.chain.back();
		const float length = net.PathLength(last.path);
		// 车尾端：车头方向是弧长增大时，车尾在弧长0那端。
		const bool tailAtEnd = !last.headForward;
		float x, y, z, tx, ty;
		net.Sample(last.path, tailAtEnd ? length : 0.f, x, y, z, tx, ty);
		// 车尾往外走的方向。
		const float hx = tailAtEnd ? tx : -tx, hy = tailAtEnd ? ty : -ty;
		RailLink next;
		if (!net.ChooseNext(last.path, tailAtEnd, hx, hy, preference, next)) return false;
		// next.headForward是车尾沿新路径走的方向，车头方向正好相反。
		state.chain.push_back({ next.path, !next.headForward });
		return true;
	}

	// 车头那一端往外接一段。overflow是越出的长度，接上后车头落在新段上。失败返回false。
	bool ExtendHead(const RailNetwork& net, RailState& state, int preference) {
		const RailLink first = state.chain.front();
		const float length = net.PathLength(first.path);
		const bool headAtEnd = first.headForward;
		float x, y, z, tx, ty;
		net.Sample(first.path, headAtEnd ? length : 0.f, x, y, z, tx, ty);
		const float hx = headAtEnd ? tx : -tx, hy = headAtEnd ? ty : -ty;
		RailLink next;
		if (!net.ChooseNext(first.path, headAtEnd, hx, hy, preference, next)) return false;
		state.chain.insert(state.chain.begin(), next);
		return true;
	}
}

void RailBody::Locate(const RailNetwork& net, const RailState& state, float dist, int& outPath, float& outArc) {
	outPath = -1; outArc = 0.f;
	if (state.chain.empty()) return;
	float d = max(0.f, dist);
	for (size_t i = 0; i < state.chain.size(); i++) {
		const RailLink& link = state.chain[i];
		const float length = net.PathLength(link.path);
		const float available = LinkAvailable(net, state, i);
		const float headEnd = i == 0 ? state.headArc : (link.headForward ? length : 0.f);
		if (d <= available || i + 1 == state.chain.size()) {
			d = min(d, available);
			outPath = link.path;
			outArc = link.headForward ? headEnd - d : headEnd + d;
			outArc = max(0.f, min(length, outArc));
			return;
		}
		d -= available;
	}
}

void RailBody::PointAt(const RailNetwork& net, const RailState& state, float dist, float& x, float& y, float& z) {
	int path = -1;
	float arc = 0.f;
	Locate(net, state, dist, path, arc);
	float tx, ty;
	net.Sample(path, arc, x, y, z, tx, ty);
}

bool RailBody::EnsureLength(const RailNetwork& net, RailState& state, float length, int preference) {
	for (int guard = 0; guard < 64; guard++) {
		if (Coverage(net, state) >= length) return true;
		if (!ExtendTail(net, state, preference)) return false;
	}
	return Coverage(net, state) >= length;
}

void RailBody::Trim(const RailNetwork& net, RailState& state, float length) {
	float covered = 0.f;
	for (size_t i = 0; i < state.chain.size(); i++) {
		covered += LinkAvailable(net, state, i);
		if (covered >= length) {
			state.chain.resize(i + 1);
			return;
		}
	}
}

float RailBody::Move(const RailNetwork& net, RailState& state, float ds, int preference, float length) {
	if (state.chain.empty() || fabsf(ds) < 1e-7f) return 0.f;
	if (ds > 0.f) {
		float moved = ds;
		RailLink* head = &state.chain.front();
		state.headArc += head->headForward ? ds : -ds;
		for (int guard = 0; guard < 64; guard++) {
			head = &state.chain.front();
			const float pathLength = net.PathLength(head->path);
			const float overflow = head->headForward ? state.headArc - pathLength : -state.headArc;
			if (overflow <= 0.f) break;
			if (!ExtendHead(net, state, preference)) {
				state.headArc = head->headForward ? pathLength : 0.f; // 走到头：停在端头
				moved -= overflow;
				break;
			}
			const RailLink& next = state.chain.front();
			state.headArc = next.headForward ? overflow : net.PathLength(next.path) - overflow;
		}
		Trim(net, state, length);
		return moved;
	}

	// 倒车：先让车尾那端够长，再把车头往后收。
	float move = -ds;
	for (int guard = 0; guard < 64 && Coverage(net, state) < length + move; guard++) {
		if (!ExtendTail(net, state, preference)) break;
	}
	move = min(move, max(0.f, Coverage(net, state) - length));
	float remaining = move;
	for (int guard = 0; guard < 64 && remaining > 0.f && !state.chain.empty(); guard++) {
		const float available = LinkAvailable(net, state, 0);
		if (remaining < available || state.chain.size() == 1) {
			const float step = min(remaining, available);
			state.headArc += state.chain[0].headForward ? -step : step;
			remaining -= step;
			break;
		}
		// 车头退出了第一段，落到第二段靠车头那端。
		remaining -= available;
		state.chain.erase(state.chain.begin());
		const RailLink& next = state.chain.front();
		state.headArc = next.headForward ? net.PathLength(next.path) : 0.f;
	}
	Trim(net, state, length);
	return -(move - remaining);
}

void RailBody::PredictAhead(const RailNetwork& net, const RailState& state, bool forward, float distance, int preference, float length,
	vector<Span>& outSpans) {
	outSpans.clear();
	if (state.chain.empty() || distance <= 0.f) return;
	int path = -1;
	float arc = 0.f;
	bool increasing = true;
	if (forward) {
		path = state.chain[0].path;
		arc = state.headArc;
		increasing = state.chain[0].headForward;
	}
	else {
		// 车尾：链上距车头length处，沿车头方向的反方向走。
		float d = length;
		size_t index = state.chain.size() - 1;
		for (size_t i = 0; i < state.chain.size(); i++) {
			const float available = LinkAvailable(net, state, i);
			if (d <= available || i + 1 == state.chain.size()) { index = i; break; }
			d -= available;
		}
		Locate(net, state, length, path, arc);
		increasing = !state.chain[index].headForward;
	}
	float remaining = distance;
	for (int guard = 0; guard < 64 && remaining > 1e-5f && path >= 0; guard++) {
		const float pathLength = net.PathLength(path);
		const float end = increasing ? min(pathLength, arc + remaining) : max(0.f, arc - remaining);
		outSpans.push_back({ path, arc, end });
		remaining -= fabsf(end - arc);
		if (remaining <= 1e-5f) break;
		float x, y, z, tx, ty;
		net.Sample(path, increasing ? pathLength : 0.f, x, y, z, tx, ty);
		RailLink next;
		if (!net.ChooseNext(path, increasing, increasing ? tx : -tx, increasing ? ty : -ty, preference, next)) break;
		path = next.path;
		increasing = next.headForward;
		arc = increasing ? 0.f : net.PathLength(path);
	}
}

void RailBody::BodySpans(const RailNetwork& net, const RailState& state, float length, vector<Span>& outSpans) {
	outSpans.clear();
	float remaining = length;
	for (size_t i = 0; i < state.chain.size() && remaining > 1e-5f; i++) {
		const RailLink& link = state.chain[i];
		const float pathLength = net.PathLength(link.path);
		const float headEnd = i == 0 ? state.headArc : (link.headForward ? pathLength : 0.f);
		const float available = LinkAvailable(net, state, i);
		const float use = min(available, remaining);
		outSpans.push_back({ link.path, headEnd, link.headForward ? headEnd - use : headEnd + use });
		remaining -= use;
	}
}

// ---- RailOccupancy ----

void RailOccupancy::Build(const RailNetwork& net) {
	Clear();
	pathFirstCell.clear();
	pathCellCount.clear();
	cells.clear();
	const int pathCount = net.PathCount();
	for (int p = 0; p < pathCount; p++) {
		const int count = max(1, static_cast<int>(ceilf(net.PathLength(p) / kRailCellStep)));
		pathFirstCell.push_back(static_cast<int>(cells.size()));
		pathCellCount.push_back(count);
		cells.resize(cells.size() + count);
	}

	// 每条路径按kConflictSample取点，按kRailConflictDistance分格做空间索引，不同路径上离得近(且高度差不大)的点所在格子互相冲突。
	struct Sample { float x, y, z; int path; int cell; };
	vector<Sample> samples;
	for (int p = 0; p < pathCount; p++) {
		const float length = net.PathLength(p);
		const int steps = max(1, static_cast<int>(ceilf(length / kConflictSample)));
		for (int i = 0; i <= steps; i++) {
			const float arc = length * static_cast<float>(i) / static_cast<float>(steps);
			Sample sample;
			float tx, ty;
			net.Sample(p, arc, sample.x, sample.y, sample.z, tx, ty);
			sample.path = p;
			sample.cell = CellIndex(p, arc);
			samples.push_back(sample);
		}
	}
	const float grid = kRailConflictDistance;
	auto key = [grid](float x, float y, int dx, int dy) {
		const long long gx = static_cast<long long>(floorf(x / grid)) + dx;
		const long long gy = static_cast<long long>(floorf(y / grid)) + dy;
		return (gx << 32) ^ (gy & 0xffffffffLL);
	};
	unordered_map<long long, vector<int>> buckets;
	for (int i = 0; i < static_cast<int>(samples.size()); i++) buckets[key(samples[i].x, samples[i].y, 0, 0)].push_back(i);
	vector<unordered_set<int>> conflictSets(cells.size());
	const float limitSq = kRailConflictDistance * kRailConflictDistance;
	for (const Sample& a : samples) {
		for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
			auto it = buckets.find(key(a.x, a.y, dx, dy));
			if (it == buckets.end()) continue;
			for (int j : it->second) {
				const Sample& b = samples[j];
				if (b.path == a.path || b.cell == a.cell) continue;
				const float ex = a.x - b.x, ey = a.y - b.y;
				if (ex * ex + ey * ey > limitSq || fabsf(a.z - b.z) > kConflictHeight) continue;
				conflictSets[a.cell].insert(b.cell);
			}
		}
	}
	for (size_t c = 0; c < cells.size(); c++) {
		cells[c].conflicts.assign(conflictSets[c].begin(), conflictSets[c].end());
		sort(cells[c].conflicts.begin(), cells[c].conflicts.end());
	}
}

void RailOccupancy::Clear() {
	for (Cell& cell : cells) cell.owner = nullptr;
	owned.clear();
}

int RailOccupancy::CellIndex(int path, float arc) const {
	if (path < 0 || path >= static_cast<int>(pathFirstCell.size())) return -1;
	const int count = pathCellCount[path];
	const int k = max(0, min(count - 1, static_cast<int>(floorf(arc / kRailCellStep))));
	return pathFirstCell[path] + k;
}

bool RailOccupancy::IsFree(const void* owner, int cell, const void** outBlocker) const {
	const Cell& c = cells[cell];
	if (c.owner && c.owner != owner) { if (outBlocker) *outBlocker = c.owner; return false; }
	for (int other : c.conflicts) {
		const void* otherOwner = cells[other].owner;
		if (otherOwner && otherOwner != owner) { if (outBlocker) *outBlocker = otherOwner; return false; }
	}
	return true;
}

void RailOccupancy::Take(const void* owner, int cell) {
	Cell& c = cells[cell];
	if (c.owner) return;
	c.owner = owner;
	owned[owner].push_back(cell);
}

void RailOccupancy::Release(const void* owner) {
	auto it = owned.find(owner);
	if (it == owned.end()) return;
	for (int cell : it->second) {
		if (cells[cell].owner == owner) cells[cell].owner = nullptr;
	}
	owned.erase(it);
}

void RailOccupancy::Claim(const void* owner, const vector<RailBody::Span>& spans) {
	for (const RailBody::Span& span : spans) {
		const int a = CellIndex(span.path, span.arc0), b = CellIndex(span.path, span.arc1);
		if (a < 0 || b < 0) continue;
		for (int c = min(a, b); c <= max(a, b); c++) Take(owner, c);
	}
}

float RailOccupancy::Reserve(const void* owner, const vector<RailBody::Span>& spans, const void** outBlocker) {
	if (outBlocker) *outBlocker = nullptr;
	float travelled = 0.f;
	for (const RailBody::Span& span : spans) {
		if (span.path < 0 || span.path >= static_cast<int>(pathFirstCell.size())) break;
		const bool increasing = span.arc1 >= span.arc0;
		const int first = CellIndex(span.path, span.arc0), last = CellIndex(span.path, span.arc1);
		const int step = increasing ? 1 : -1;
		for (int c = first;; c += step) {
			if (!IsFree(owner, c, outBlocker)) {
				// 能走到这个格子靠近自己的那条边。
				const int k = c - pathFirstCell[span.path];
				const float edge = increasing ? k * kRailCellStep : (k + 1) * kRailCellStep;
				return travelled + max(0.f, increasing ? edge - span.arc0 : span.arc0 - edge);
			}
			Take(owner, c);
			if (c == last) break;
		}
		travelled += fabsf(span.arc1 - span.arc0);
	}
	return travelled;
}
