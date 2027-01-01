#pragma once

#include "class.h"

#include "common/archive.h"
#include "common/mod.h"
#include "common/json.h"

#include <string>
#include <vector>
#include <utility>
#include "common/utility.h"
#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "map/green.h"
#include "map/component.h"
#include <unordered_map>


// 存档/读档的Core侧编排，详见save.md

// 游戏版本字符串，只写进manifest用于显示/排查，不参与兼容性判断。发版时手动改。
#define SAVE_GAME_VERSION "0.1.0"

// 段名(各域自己的段名定义在各自的*_save.h里)。
#define SAVE_SECTION_MANIFEST "manifest"
// 全部Script的运行时状态(script.h)。读档时这一段存在就跳过开局的game_start广播，并恢复
// 门/市民/车辆上脚本加过的交互选项。
#define SAVE_SECTION_SCRIPTS "world.scripts"
// 所有随机流的种子和状态(random.h的RandomRegistry)，读档后接着原序列走。这一段在格式校验中是可选的：
// 不存在时跳过覆盖，保留按config播种的流。
#define SAVE_SECTION_RANDOM "world.random"
// UE侧状态(JSON，由ForeverSaveSubsystem读写)：当前操控的市民/车辆等。
#define SAVE_SECTION_UE "ue"

// 段版本表：每个段的当前版本和还能读的最旧版本，规则见save.md"版本号"一节
struct SaveSectionVersion {
	const char* name;
	int current;
	int minimum;
};
const std::vector<SaveSectionVersion>& GetSaveSectionVersions();

// manifest里的一条mod记录：按(jsonKey, modId)记，jsonKey指明它属于哪个concept/Factory(id本身按约定全局唯一)，
// args是config.json里的参数字符串，stateVersion是保存时这个mod的GetStateVersion()(没有存活实例时为0)，
// counter是保存时这个mod类的命名计数器(-1表示没有/不恢复)。
struct SaveModRecord {
	std::string conceptKey; // config.json里的"<concept>_mods"
	std::string modId;
	std::string args;
	int stateVersion = 0;
	int counter = -1;
};

struct SaveManifest {
	std::string gameVersion;
	std::string mainStory;                // main_story(脚本mod名)
	std::vector<std::string> storyScripts; // Story screen的脚本，只存脚本名
	std::vector<SaveModRecord> mods;
	std::vector<std::string> scripts;     // 用到的全部脚本名(资源检查用)
	std::vector<std::string> layouts;     // 用到的全部.layout模板名(资源检查用)

	JsonValue ToJson() const;
	static bool FromJson(const JsonValue& json, SaveManifest& out, std::string& error);
};

// StateWriter/StateReader的JSON实现(宿主侧)，mod的SaveState/LoadState就写读这里。
class JsonStateWriter : public StateWriter {
public:
	JsonStateWriter();

	virtual void SetInt(const char* key, int64_t value) override;
	virtual void SetDouble(const char* key, double value) override;
	virtual void SetBool(const char* key, bool value) override;
	virtual void SetString(const char* key, const char* value) override;
	virtual void SetBytes(const char* key, const void* data, int64_t size) override;
	virtual void BeginObject(const char* key) override;
	virtual void EndObject() override;
	virtual void BeginArray(const char* key) override;
	virtual void EndArray() override;

	// 写完之后取结果(未闭合的层级会自动闭合)。
	JsonValue Finish();

private:
	void Put(const char* key, const JsonValue& value);
	void Close();

	std::vector<std::pair<std::string, JsonValue>> stack;
};

class JsonStateReader : public StateReader {
public:
	JsonStateReader(const JsonValue& root, int savedVersion);

	virtual int GetSavedVersion() const override;
	virtual bool Has(const char* key) const override;
	virtual int64_t GetInt(const char* key, int64_t fallback = 0) const override;
	virtual double GetDouble(const char* key, double fallback = 0.0) const override;
	virtual bool GetBool(const char* key, bool fallback = false) const override;
	virtual const char* GetString(const char* key, const char* fallback = "") const override;
	virtual int64_t GetBytes(const char* key, void* out, int64_t outCapacity) const override;
	virtual bool EnterObject(const char* key) override;
	virtual void ExitObject() override;
	virtual bool EnterArray(const char* key) override;
	virtual void ExitArray() override;
	virtual int GetArraySize() const override;
	virtual bool EnterArrayElement(int index) override;
	virtual int64_t GetIntAt(int index, int64_t fallback = 0) const override;
	virtual double GetDoubleAt(int index, double fallback = 0.0) const override;
	virtual const char* GetStringAt(int index, const char* fallback = "") const override;

private:
	const JsonValue* Current() const;
	const JsonValue* Member(const char* key) const;
	const JsonValue* Element(int index) const;

	JsonValue root;
	int savedVersion;
	std::vector<const JsonValue*> stack;
	mutable std::string scratch;
};


// 存档时传给SaveGame的当前世界(还没生成的域传nullptr，对应的段就不写)。
struct SaveWorld {
	const Map* map = nullptr;
	const Populace* populace = nullptr;
	const Society* society = nullptr;
	const Industry* industry = nullptr;
	const Traffic* traffic = nullptr;
	const Story* story = nullptr;
	const Player* player = nullptr;
	const Polit* polit = nullptr;
};

class SaveGame {
public:
	// 收集当前进程的manifest：启用的mod(按Config)、各mod的命名计数器和状态版本(按Factory里的
	// 存活实例)、脚本名、布局模板名(按map里各建筑的楼层模板快照)。
	static SaveManifest BuildManifest(const SaveWorld& world);

	// 生成存档"压缩体"里的分段容器，段列表见save.md
	static SaveArchive BuildArchive(const SaveWorld& world);

	// 加载前校验(不改任何状态)：段版本、manifest解析、mod是否都被已发现的DLL提供、依赖、
	// 脚本/布局资源是否都在。返回错误列表(空=通过)，manifest解析成功时写进outManifest。
	static std::vector<std::string> ValidateArchive(const SaveArchive& archive, SaveManifest& outManifest);
	// 只查存档自身：段版本/必需段/manifest。不依赖当前启用了哪些mod，可在旧世界卸载前调用。
	static std::vector<std::string> ValidateArchiveStructure(const SaveArchive& archive, SaveManifest& outManifest);
	// 查manifest里的mod/依赖/脚本/布局在当前Config下是否齐全；必须在应用目标manifest之后调用。
	static std::vector<std::string> ValidateManifestForCurrentConfig(const SaveManifest& manifest);

	// 读档前的配置快照：ApplyManifestConfig之后校验失败时用它恢复。
	struct ConfigSnapshot {
		std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> conceptMods;
		std::vector<std::string> storyScripts;
		std::string mainStory;
	};

	// 取当前Config的mod集合/剧情脚本快照。
	static ConfigSnapshot CaptureConfigSnapshot();

	// 把存档用到的mod集合/剧情脚本设成当前Config(只改内存)并Registry::ReloadModArgs()，返回改之前的快照。
	static ConfigSnapshot ApplyManifestConfig(const SaveManifest& manifest);
	// 恢复Config的mod集合/剧情脚本。reloadMods=false用于旧世界已经卸掉、还没开新局的回菜单路径：
	// 只恢复配置字段，不把旧DLL重新加载进菜单。
	static void RestoreConfig(const ConfigSnapshot& snapshot, bool reloadMods = true);

	// mod是否真的注册进了Factory(DLL已加载且已启用)，必须在ApplyManifestConfig之后调用，见save.md
	static std::vector<std::string> ValidateModsRegistered(const SaveManifest& manifest);

	// mod状态版本检查：存档里某个mod的stateVersion比当前mod的GetStateVersion()还新就报错。只对
	// stateVersion>0的mod检查(要临时创建一个实例取版本)，必须在ApplyManifestConfig之后调用。
	static std::vector<std::string> ValidateModStateVersions(const SaveManifest& manifest);

	// 把每个mod类的命名计数器恢复成存档里的值(临时创建一个实例、SetInstanceCounter、再销毁)。
	// 读档时在地图按存档恢复之后、其余域重建之前调用，之后新建的mod实例才会接着存档时的编号。
	static void RestoreInstanceCounters(const SaveManifest& manifest);

	// 新开局用：把所有已启用mod的命名计数器清零(每个id临时创建一个实例、SetInstanceCounter(0)、再销毁)。
	// 正常卸载重载的dll计数器本来为0；因泄漏被Registry留在进程里的dll不重新加载，所以新开局仍要显式清零。
	// 必须在上一局的mod实例全部销毁之后、这一局创建任何mod实例之前调用；读档不调(读档走RestoreInstanceCounters)。
	static void ResetInstanceCounters();

	// 把存档里的随机流状态覆盖到RandomRegistry(存档没有这一段=成功且什么都不做；有但截断/有多余字节=失败)。必须在读档重建完世界之后调用——
	// 重建过程中构造Citizen等会抽随机，最后覆盖才能让流停在存档时的位置。
	static bool RestoreRandom(const SaveArchive& archive, std::string& error);
};


// 跨域存档引用的统一编码，详见save.md"跨域引用"一节
namespace SaveRefs {
	template <typename T>
	int IndexOf(const std::vector<T*>& list, const T* item) {
		for (size_t i = 0; i < list.size(); i++) {
			if (list[i] == item) return static_cast<int>(i);
		}
		return -1;
	}

	inline void WriteRoom(const Room* room, ByteWriter& w) {
		const Building* building = room ? room->GetParentBuilding() : nullptr;
		w.Str(building ? building->GetName() : std::string());
		w.I32(building ? IndexOf(building->GetRooms(), room) : -1);
	}

	inline Room* ReadRoom(const Map& map, ByteReader& r) {
		std::string buildingName = r.Str();
		int index = r.I32();
		if (buildingName.empty() || index < 0) return nullptr;
		Building* building = map.GetBuilding(buildingName);
		if (!building || index >= static_cast<int>(building->GetRooms().size())) return nullptr;
		return building->GetRooms()[index];
	}

	// 绿化区按Map::GetGreens()下标(生成/读档顺序一致)，-1=空。
	inline void WriteGreen(const Map& map, const Green* green, ByteWriter& w) {
		w.I32(green ? IndexOf(map.GetGreens(), green) : -1);
	}
	inline Green* ReadGreen(const Map& map, ByteReader& r) {
		int index = r.I32();
		if (index < 0 || index >= static_cast<int>(map.GetGreens().size())) return nullptr;
		return map.GetGreens()[index];
	}

	inline void WriteComponent(const Component* component, ByteWriter& w) {
		const Building* building = component ? component->GetParentBuilding() : nullptr;
		w.Str(building ? building->GetName() : std::string());
		w.I32(building ? IndexOf(building->GetComponents(), component) : -1);
	}

	inline Component* ReadComponent(const Map& map, ByteReader& r) {
		std::string buildingName = r.Str();
		int index = r.I32();
		if (buildingName.empty() || index < 0) return nullptr;
		Building* building = map.GetBuilding(buildingName);
		if (!building || index >= static_cast<int>(building->GetComponents().size())) return nullptr;
		return building->GetComponents()[index];
	}

	inline void WriteTime(const Time& t, ByteWriter& w) {
		w.I32(t.GetYear()); w.I32(t.GetMonth()); w.I32(t.GetDay());
		w.I32(t.GetHour()); w.I32(t.GetMinute()); w.I32(t.GetSecond()); w.I32(t.GetMillisecond());
	}

	// mod实例 -> 注册id(Factory::Create用的那个id，不一定等于mod->GetType())，从Factory的存活实例表里查。
	template <typename F, typename M>
	std::unordered_map<const M*, std::string> LiveIds(const F& factory) {
		std::unordered_map<const M*, std::string> ids;
		for (auto& [id, mod] : factory.GetLiveInstances()) ids[mod] = id;
		return ids;
	}
	template <typename M>
	std::string LookupId(const std::unordered_map<const M*, std::string>& ids, const M* mod) {
		auto it = ids.find(mod);
		return it != ids.end() ? it->second : std::string();
	}

	// mod自己的状态(SaveState/LoadState)：状态版本+JSON文本。mod没有实现时是"{}"。
	template <typename M>
	void WriteModState(const M* mod, ByteWriter& w) {
		JsonStateWriter writer;
		int version = 0;
		if (mod) {
			MOD_CALL(mod, mod->SaveState(writer));
			version = MOD_CALL(mod, mod->GetStateVersion());
		}
		w.I32(version);
		w.Str(writer.Finish().WriteCompact());
	}

	// 读回并交给mod->LoadState。文本解析失败返回false(调用方打警告，mod保持新建时的状态)。
	template <typename M>
	bool ReadModState(M* mod, ByteReader& r) {
		int version = r.I32();
		std::string text = r.Str();
		if (!mod || text.empty()) return true;
		JsonValue root;
		JsonReader reader;
		if (!reader.Parse(text, root, false)) return false;
		JsonStateReader stateReader(root, version);
		MOD_CALL(mod, mod->LoadState(stateReader));
		return true;
	}

	inline Time ReadTime(ByteReader& r) {
		int y = r.I32(), mon = r.I32(), d = r.I32(), h = r.I32(), min = r.I32(), s = r.I32(), ms = r.I32();
		return Time(y, mon, d, h, min, s, ms);
	}
}
