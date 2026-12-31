#include "asset_bed_fixture.h"

using namespace std;

int BedFixtureAsset::counts[VariantCount] = {};

namespace {
	struct BedVariantInfo {
		const char* id;
		const char* mesh;
		float size;
	};
	const BedVariantInfo kBeds[] = {
		{ "asset_bed_single_a", "/Game/Asset/Basic/Room/Mesh/Bed_Single_A.Bed_Single_A", 1.0f },
		{ "asset_bed_single_b", "/Game/Asset/Basic/Room/Mesh/Bed_Single_B.Bed_Single_B", 1.0f },
		{ "asset_bed_double_a", "/Game/Asset/Basic/Room/Mesh/Bed_Double_A.Bed_Double_A", 1.8f },
		{ "asset_bed_double_b", "/Game/Asset/Basic/Room/Mesh/Bed_Double_B.Bed_Double_B", 1.8f },
		{ "asset_bed_double_c", "/Game/Asset/Basic/Room/Mesh/Bed_Double_C.Bed_Double_C", 1.5f },
	};
}

BedFixtureAsset::BedFixtureAsset(int inVariant) : variant(inVariant), id(counts[inVariant]++) {
}

const char* BedFixtureAsset::GetId(int inVariant) {
	return kBeds[inVariant].id;
}

const char* BedFixtureAsset::FindAssetId(const string& assetPath) {
	for (int i = 0; i < VariantCount; i++) {
		const char* meshName = kBeds[i].mesh;
		const string objectName = string(meshName).substr(string(meshName).rfind('/') + 1);
		const string meshNameOnly = objectName.substr(0, objectName.find('.'));
		if (assetPath.find(meshNameOnly) != string::npos) return kBeds[i].id;
	}
	return nullptr;
}

const char* BedFixtureAsset::GetType() const {
	return kBeds[variant].id;
}

const char* BedFixtureAsset::GetName() {
	name = string(GetType()) + to_string(id);
	return name.data();
}

void BedFixtureAsset::SetProperty() {
	mobility = AssetMobility::Fixture;
	weight = 20.f;
	size = kBeds[variant].size;
	twoHanded = true;
	stackable = false;
	usable = 0;
	backpack = false;
	assetPath = kBeds[variant].mesh;
	meshScale = 1.5f;
	milestoneNames = { "fixture_bed" };
}

int BedFixtureAsset::GetInstanceCounter() const { return counts[variant]; }

void BedFixtureAsset::SetInstanceCounter(int value) { counts[variant] = value; }
