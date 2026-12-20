#include "zone_mod.h"

using namespace std;

void ZoneMod::AddDecoration(const DecorationSpec& spec) {
	if (spec.assetPath.empty()) return;
	decorations.push_back(spec);
}

void ZoneMod::AddTreeSingle(const PointParams& position, float scale, const string& assetPath, const string& animPath) {
	trees.AddSingle(position, scale, assetPath, animPath);
}

void ZoneMod::AddTreeLine(const PointParams& from, const PointParams& to, int num, float scale,
	const string& assetPath, const string& animPath) {
	trees.AddLine(from, to, num, scale, assetPath, animPath);
}

void ZoneMod::AddTreeArea(const PointParams& from, const PointParams& to, int num, float scale,
	const string& assetPath, const string& animPath) {
	trees.AddArea(from, to, num, scale, assetPath, animPath);
}
