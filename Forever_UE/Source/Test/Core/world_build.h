#pragma once

#include "class.h"

#include <map>
#include <string>
#include <vector>

class ScriptRuntime;
class ScriptHost;

struct WorldStage {
	std::string name;
	double seconds = 0;
	double privateMB = 0;                 // 阶段结束时进程私有内存(MB)，相邻阶段之差就是该阶段的内存占用
	unsigned long long unscopedDelta = 0; // 这个阶段里没包随机作用域的抽取次数
	std::string signature;                // 阶段结束时的状态签名(随机流状态+各域计数+地形哈希)，同种子必须逐阶段一致
};

// 一个完整的无画面世界(和AForeverFrameworkActor同一个编排顺序，去掉UE可视化步骤)。
// 故意不析构：Core对象之间互相持有裸指针，进程随后就退出。
struct TestWorld {
	Map* map = nullptr;
	Populace* populace = nullptr;
	Society* society = nullptr;
	Industry* industry = nullptr;
	Traffic* traffic = nullptr;
	Story* story = nullptr;
	Player* player = nullptr;
	Polit* polit = nullptr;
	ScriptRuntime* scriptRuntime = nullptr; // 游戏同一份Core运行时；长期测试循环每步TickTestScripts
	ScriptHost* scriptHost = nullptr;
	double scriptClockSeconds = 0.0;
	std::vector<WorldStage> stages;
	int mapSize = 0;
};

// 读config(seed==0表示不注入种子)、刷新Registry。种子通过临时config的顶层"seed"注入，临时文件放在workDir。
bool LoadTestConfig(const std::string& basePath, unsigned long long seed, const std::string& workDir, std::string& error);

// 按顺序生成整个世界，每个阶段记耗时和unscopedDelta。失败(异常)返回false并写error。
bool BuildWorld(TestWorld& world, int mapSize, std::string& error);
// 跳时间/每日循环的Core-only脚本推进：补发game_start、发到期计时器、推进默认同步步行(nowSeconds用脚本时钟)。
void TickTestScripts(TestWorld& world, double deltaSeconds);

// 全部域的确定性指纹：key->value，两次同种子运行必须逐项相同。
std::map<std::string, std::string> ComputeFingerprint(TestWorld& world);
