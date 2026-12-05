#include "suites.h"

#include "test_framework.h"
#include "world_build.h"

#include "common/config.h"

#include <filesystem>
#include <string>

using namespace std;
namespace fs = std::filesystem;

// lint套件：不生成世界，只查"构建产物和源码是否一致"这类历史上最贵的坑——
// mod DLL用的Dependence和游戏的不一致 = 虚表/结构体布局可能已不一致(跨DLL读越界、崩溃)，见cross_dll_allocator_crash。
// 一致性看dll里编进去的FOREVER_DEPENDENCE_VERSION(Config发现阶段比对，不一致的dll不加载)，不看文件时间戳。

void RunLintSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("lint", 0, options.selfCommand + " --suite lint");
	string error;
	if (!LoadTestConfig(options.configPath, 0, options.outDir, error)) {
		run.Check(false, "load config", error);
		return;
	}

	// 版本不一致的dll在LoadTestConfig读config时已被Config跳过，这里把它们报出来。
	const vector<string> incompatible = Config::GetIncompatibleMods();
	for (const string& reason : incompatible) run.Check(false, "mod dll matches the Dependence version", reason);
	if (incompatible.empty()) run.Check(true, "every mod dll under dll_paths matches the Dependence version");

	int dlls = 0;
	for (const string& path : Config::GetMods()) {
		error_code ec;
		if (!fs::exists(path, ec)) {
			run.Check(false, "configured mod dll exists: " + path);
			continue;
		}
		dlls++;
	}
	run.Metric("mod dlls checked", dlls, ""); // "至少有一个mod dll"由ModTest查
}
