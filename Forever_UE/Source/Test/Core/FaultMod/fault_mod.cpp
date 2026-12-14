// CoreTest fault套件专用的mod dll(见FaultMod.md)：只有一个地形mod terrain_fault，DistributeTerrain一进来就抛DataException，
// 用来验证异常真的从mod dll里抛出、穿过dll边界到宿主时，宿主能按类型接住、归类、指名mod、位置指向dll源文件，
// 卸掉dll以后报告仍完整。输出到所有dll_paths之外(Forever_UE/x64/FaultMod)，正常的config扫不到它。
#include "common/mod.h"
#include "common/error.h"
#include "map/terrain_factory.h"
#include "map/terrain_mod.h"

#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "Dependence.lib")

FOREVER_MOD_BIND_HOST

namespace {
	class FaultTerrain : public TerrainMod {
	public:
		FOREVER_MOD_GENERIC_UNIT_TEST("terrain")

		static const char* GetId() { return "terrain_fault"; }
		virtual const char* GetType() const override { return "terrain_fault"; }
		virtual const char* GetName() override { return "terrain_fault"; }
		virtual float GetPriority() const override { return 0.f; }
		virtual void SetupTexture() override {}

		virtual void DistributeTerrain(int width, int height,
			const std::function<const std::string&(int, int)>& getTerrain,
			const std::function<bool(int, int, const std::string&)>& setTerrain,
			const std::function<float(int, int)>& getHeight,
			const std::function<bool(int, int, float)>& setHeight,
			const std::function<bool(int, int, bool, float)>& setWater,
			const std::function<bool(int, int, const float*)>& setFineHeights) const override {
			// 地形是生成的第一步，在这里抛，后面的城市生成都不用跑。
			THROW_EXCEPTION(DataException, "terrain_fault: thrown on purpose inside a mod dll");
		}
	};
}

extern "C" __declspec(dllexport) void* GetModDependencies() {
	static std::vector<std::pair<std::string, std::vector<std::string>>> dependencies = { { "terrain_fault", {} } };
	return (void*)&dependencies;
}

extern "C" __declspec(dllexport) void* GetModTerrains() {
	static std::vector<std::string> mods = { "terrain_fault" };
	return (void*)&mods;
}

extern "C" __declspec(dllexport) void RegisterModTerrains(TerrainFactory* factory) {
	factory->RegisterTerrain(FaultTerrain::GetId(),
		[](const std::string& args) -> TerrainMod* { return new FaultTerrain(); },
		[](TerrainMod* mod) { delete mod; });
}

extern "C" __declspec(dllexport) void FinishModTerrains(TerrainFactory* factory) {
}
