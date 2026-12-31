#pragma once

#include "player/asset_mod.h"

// 房间里的床：原来的无mod Fixture迁移成统一的 AssetMod Fixture，可被拿起和重新摆放。
class BedFixtureAsset : public AssetMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("asset")
	explicit BedFixtureAsset(int variant);

	enum Variant {
		SingleA, SingleB, DoubleA, DoubleB, DoubleC, VariantCount
	};
	static const char* GetId(int variant);
	// 按房间家具原来的网格路径选出对应的床fixture资产id；不是床返回nullptr。
	static const char* FindAssetId(const std::string& assetPath);
	virtual const char* GetType() const override;
	virtual const char* GetDisplay() override { return (variant == SingleA || variant == SingleB) ? "单人床" : "双人床"; }
	virtual const char* GetName() override;
	virtual void SetProperty() override;

	virtual int GetInstanceCounter() const override;
	virtual void SetInstanceCounter(int value) override;

private:
	int variant;
	int id;
	std::string name;
	static int counts[VariantCount];
};
