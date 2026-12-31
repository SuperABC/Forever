#include "vegetation.h"

#include "common/random.h"
#include "common/utility.h"

#include <algorithm>
#include <cmath>


using namespace std;

namespace {
	const float kTwoPi = 6.28318530718f;
	// 随机缩放：均值1、σ=0.1的高斯，夹到[0.8,1.2](正好±2σ)。
	const float kScaleSigma = 0.1f;
	const float kScaleMin = 0.8f;
	const float kScaleMax = 1.2f;

	float RandomUnit() {
		CORE_RANDOM_SCOPE("core.map");
		return GetRandom(100000) / 100000.f;
	}
}

int Vegetation::RegisterAsset(const string& assetPath, const string& animPath) {
	const string key = assetPath + "|" + animPath;
	auto found = assetIndices.find(key);
	if (found != assetIndices.end()) return found->second;
	int index = static_cast<int>(treeAssets.size());
	treeAssets.push_back({ assetPath, animPath });
	assetIndices[key] = index;
	return index;
}

void Vegetation::RebuildAssetIndices() {
	assetIndices.clear();
	for (size_t i = 0; i < treeAssets.size(); i++) assetIndices[treeAssets[i].assetPath + "|" + treeAssets[i].animPath] = static_cast<int>(i);
}

int Vegetation::ExpandRequests(const TreeRequests& requests, const TreeFrame& frame, const PlaceFilter& filter) {
	auto toWorld = [&frame](const PointParams& p) {
		auto [lx, ly] = frame.toLocal(p);
		return frame.localToWorld(lx, ly);
		};
	int planted = 0;
	for (const TreeSingleSpec& spec : requests.singles) {
		auto [x, y] = toWorld(spec.position);
		planted += ExpandSingle(x, y, spec.scale, spec.assetPath, spec.animPath, filter);
	}
	for (const TreeLineSpec& spec : requests.lines) {
		auto [fromX, fromY] = toWorld(spec.from);
		auto [toX, toY] = toWorld(spec.to);
		planted += ExpandLine(TreeLineRequest{ fromX, fromY, toX, toY, spec.num, spec.scale, spec.assetPath, spec.animPath }, filter);
	}
	for (const TreeAreaSpec& spec : requests.areas) {
		// 两个对角先换到宿主局部坐标(轴向沿宿主，按朝向旋转过之后矩形仍然沿局部轴)，取局部中心/尺寸，
		// 中心再换世界坐标，ExpandArea按宿主旋转在矩形内采样。
		auto [ax, ay] = frame.toLocal(spec.from);
		auto [bx, by] = frame.toLocal(spec.to);
		auto [cx, cy] = frame.localToWorld((ax + bx) * 0.5f, (ay + by) * 0.5f);
		Quad quad(cx, cy, fabsf(bx - ax), fabsf(by - ay));
		planted += ExpandArea(TreeAreaRequest{ quad, spec.num, spec.scale, spec.assetPath, spec.animPath }, frame.rotation, filter);
	}
	return planted;
}

int Vegetation::ExpandSingle(float x, float y, float scale, const string& assetPath, const string& animPath, const PlaceFilter& filter) {
	if (assetPath.empty()) return 0;
	if (filter && !filter(x, y)) return 0;
	AddTree(x, y, scale, RegisterAsset(assetPath, animPath));
	return 1;
}

int Vegetation::ExpandLine(const TreeLineRequest& request, const PlaceFilter& filter) {
	if (request.num <= 0 || request.assetPath.empty()) return 0;
	int assetIndex = RegisterAsset(request.assetPath, request.animPath);
	int planted = 0;
	for (int i = 0; i < request.num; i++) {
		float t = request.num == 1 ? 0.5f : float(i) / float(request.num - 1);
		float x = request.fromX + (request.toX - request.fromX) * t;
		float y = request.fromY + (request.toY - request.fromY) * t;
		if (filter && !filter(x, y)) continue;
		AddTree(x, y, request.scale, assetIndex);
		planted++;
	}
	return planted;
}

int Vegetation::ExpandArea(const TreeAreaRequest& request, float rotation, const PlaceFilter& filter) {
	if (request.num <= 0 || request.assetPath.empty()) return 0;
	int assetIndex = RegisterAsset(request.assetPath, request.animPath);
	const Quad& quad = request.quad;
	float c = cosf(rotation), s = sinf(rotation);
	int planted = 0;
	for (int i = 0; i < request.num; i++) {
		// 局部坐标(原点在quad中心、沿quad自己的轴向)均匀采样，再绕中心旋转——和
		// Building::LocalToWorld同一套cos/sin写法。
		float relX = (RandomUnit() - 0.5f) * quad.GetSizeX();
		float relY = (RandomUnit() - 0.5f) * quad.GetSizeY();
		float x = quad.GetPosX() + relX * c - relY * s;
		float y = quad.GetPosY() + relX * s + relY * c;
		if (filter && !filter(x, y)) continue;
		AddTree(x, y, request.scale, assetIndex);
		planted++;
	}
	return planted;
}

const vector<TreeAsset>& Vegetation::GetTreeAssets() const {
	return treeAssets;
}

const vector<TreeInstance>& Vegetation::GetTrees() const {
	return trees;
}

int Vegetation::RemoveIf(const function<bool(const TreeInstance&)>& pred) {
	size_t before = trees.size();
	trees.erase(remove_if(trees.begin(), trees.end(), [&](const TreeInstance& tree) { return pred(tree); }), trees.end());
	return static_cast<int>(before - trees.size());
}

void Vegetation::AddTree(float x, float y, float baseScale, int assetIndex) {
	TreeInstance tree;
	tree.id = nextId++;
	tree.x = x;
	tree.y = y;
	tree.yaw = RandomUnit() * kTwoPi;
	tree.scale = baseScale * clamp(GetRandomNormal(1.f, kScaleSigma), kScaleMin, kScaleMax);
	tree.assetIndex = assetIndex;
	trees.push_back(tree);
}
