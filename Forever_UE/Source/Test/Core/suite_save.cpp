#include "suites.h"

#include "test_framework.h"
#include "world_build.h"

#include "common/random.h"
#include "common/save.h"
#include "polit/polit.h"
#include "common/archive.h"
#include "common/step.h"
#include "map/map.h"
#include "map/building.h"
#include "map/room.h"
#include "populace/populace.h"
#include "common/utility.h"
#include "common/implement.h"
#include "story/change.h"
#include "populace/citizen.h"
#include "society/society.h"
#include "player/player.h"
#include "player/asset.h"
#include "player/sms.h"
#include "story/event.h"
#include "common/config.h"
#include "common/path.h"
#include "common/registry.h"
#include "society/emigration.h"
#include "society/economy.h"
#include "society/settlement.h"
#include "populace/household.h"
#include "populace/demography.h"
#include "common/error.h"
#include <memory>
#include "society/organization.h"
#include "map/component.h"
#include "society/job.h"
#include "society/ledger.h"
#include "story/script.h"
#include "industry/industry.h"
#include "map/zone.h"
#include "traffic/traffic.h"
#include "story/story.h"
#include "player/canvas.h"
#include "player/navigation.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

using namespace std;

// 存档套件(在子进程里、世界生成并推进几天之后运行)：存档幂等、容器序列化/解析、截断与损坏不崩、
// 人口/社会段读回再存、随机流状态覆盖。mod名计数器会让带mod名字的段字节有差异，所以社会段只比账本部分。

namespace {
	SaveWorld ToSaveWorld(const TestWorld& world) {
		SaveWorld save;
		save.map = world.map;
		save.populace = world.populace;
		save.society = world.society;
		save.industry = world.industry;
		save.traffic = world.traffic;
		save.story = world.story;
		save.player = world.player;
		save.polit = world.polit;
		return save;
	}

	void AdvanceDays(TestWorld& world, int days) {
		WorldDomains domains;
		domains.map = world.map;
		domains.populace = world.populace;
		domains.society = world.society;
		domains.industry = world.industry;
		domains.traffic = world.traffic;
		domains.story = world.story;
		domains.player = world.player;
		domains.polit = world.polit;
		for (int day = 0; day < days; day++) {
			Time next = *world.player->GetTime();
			next.SetTime(0, 0, 0, 0);
			next.AddDays(1);
			world.player->SetTime(next);
			const bool crossed = world.player->CrossDay();
			WorldStep::Step(domains, crossed, WorldStepHooks());
			TickTestScripts(world, 86400.0);
		}
	}

	// 两份存档逐段字节比较，返回第一处不同的段名(都一样返回空串)。
	string FirstDifferentSection(const SaveArchive& a, const SaveArchive& b) {
		if (a.GetSections().size() != b.GetSections().size()) return "section count";
		for (const SaveSection& section : a.GetSections()) {
			const SaveSection* other = b.Find(section.name);
			if (!other) return section.name + " (missing)";
			if (section.data != other->data) return section.name;
		}
		return "";
	}

	void CheckArchiveContainer(const SaveArchive& archive) {
		TestRun& run = TestRun::Get();
		// JSON写出要转义引号、反斜杠和控制字符：config.json里的mod参数、存档manifest带这些字符时，写出来的文件必须能原样读回。
		{
			const string tricky = "--path=\"C:\\maps\\a b.terrain\"\tline1\nline2\x01";
			const string trickyKey = "key \"quoted\"\\";
			JsonValue root;
			root["value"] = tricky;
			root[trickyKey] = 1;
			for (int styled = 0; styled < 2; styled++) {
				FastWriter fast;
				StyledWriter pretty;
				const string text = styled ? pretty.Write(root) : fast.Write(root);
				JsonReader reader;
				JsonValue back;
				const bool ok = reader.Parse(text, back, false);
				run.Check(ok && back["value"].AsString() == tricky && back[trickyKey].AsInt() == 1,
					styled ? "styled json writer escapes strings and keys" : "fast json writer escapes strings and keys", text);
			}
		}
		const vector<uint8_t> bytes = archive.Serialize();
		run.Metric("archive bytes", static_cast<double>(bytes.size()), "B");
		SaveArchive parsed;
		string error;
		run.Check(parsed.Parse(bytes.data(), bytes.size(), error), "archive Parse accepts its own Serialize", error);
		run.Check(parsed.Serialize() == bytes, "archive Serialize->Parse->Serialize is byte identical");

		// 截断：任何长度的前缀要么被拒绝要么解析成功，但不能崩(崩=整个套件失败)。
		int accepted = 0;
		for (size_t k = 0; k < 40; k++) {
			const size_t length = bytes.size() * k / 40;
			SaveArchive truncated;
			string truncError;
			if (truncated.Parse(bytes.data(), length, truncError)) accepted++;
		}
		run.Check(accepted < 40, "most truncated archives are rejected", to_string(accepted) + "/40 prefixes accepted");

		// 小型fuzz：翻转头部和随机位置的字节。
		unsigned long long state = 0x9E3779B97F4A7C15ULL;
		for (int k = 0; k < 200; k++) {
			vector<uint8_t> broken = bytes;
			state = state * 6364136223846793005ULL + 1442695040888963407ULL;
			const size_t position = k < 60 ? (state >> 33) % min<size_t>(broken.size(), 64) : (state >> 33) % broken.size();
			broken[position] ^= static_cast<uint8_t>(1u << ((state >> 20) % 8));
			SaveArchive fuzzed;
			string fuzzError;
			fuzzed.Parse(broken.data(), broken.size(), fuzzError);
		}
		// 不崩就算过：崩了整个子进程失败，由"child process finished"那条检查报出来。
	}

	void CheckPopulaceRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		// spawn_npc不写simulation的市民不参与模拟，这个标记要跟着存档。
		Citizen* outsider = world.populace->GetCitizens().front();
		const bool wasSimulated = outsider->IsInSimulation();
		outsider->SetInSimulation(false);
		SaveArchive first;
		MapSaveCodec::Save(*world.map, first);
		PopulaceSaveCodec::Save(*world.populace, *world.map, nullptr, first);
		outsider->SetInSimulation(wasSimulated);
		string error;
		Map* map2 = MapSaveCodec::Load(first, error);
		run.Check(map2 != nullptr, "map section loads back", error);
		if (!map2) return;
		vector<pair<JobExperience*, int>> pending;
		Populace* populace2 = PopulaceSaveCodec::Load(first, *map2, pending, error);
		run.Check(populace2 != nullptr, "populace section loads back", error);
		if (!populace2) return;
		SaveArchive second;
		PopulaceSaveCodec::Save(*populace2, *map2, nullptr, second);
		run.Check(first.Find(SAVE_SECTION_POPULACE)->data == second.Find(SAVE_SECTION_POPULACE)->data,
			"populace section round trip is byte identical");
		run.Check(populace2->GetCitizens().size() == world.populace->GetCitizens().size(), "citizen count survives the round trip");
		const Citizen* loadedOutsider = populace2->FindCitizenByName(outsider->GetName());
		int outsiders = 0;
		for (const Citizen* citizen : populace2->GetCitizens()) if (citizen && !citizen->IsInSimulation()) outsiders++;
		run.Check(loadedOutsider && !loadedOutsider->IsInSimulation() && outsiders == 1,
			"a citizen outside the simulation stays outside after loading, everyone else stays inside", to_string(outsiders));
	}

	// 房间家具存读一致：读档不重新Layout，所以每个Room的家具(网格路径+位置+朝向+缩放)必须原样回来。
	void CheckFurnitureRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		for (const auto& entry : world.map->GetBuildings()) {
			const size_t count = entry.second->GetWindowInstances().size();
			if (count == 0) continue;
			entry.second->SetWindowBroken(0, true);
			entry.second->SetWindowBroken(count - 1, true);
		}
		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		string error;
		Map* loaded = MapSaveCodec::Load(archive, error);
		run.Check(loaded != nullptr, "map loads back for the furniture check", error);
		if (!loaded) return;
		size_t total = 0, mismatchedRooms = 0, missingBuildings = 0, mismatchedWindows = 0;
		size_t slotTotal = 0, offRoadSlots = 0, mismatchedSlotRooms = 0;
		for (const auto& entry : world.map->GetBuildings()) {
			auto other = loaded->GetBuildings().find(entry.first);
			if (other == loaded->GetBuildings().end()) { missingBuildings++; continue; }
			const vector<Room*>& a = entry.second->GetRooms();
			const vector<Room*>& b = other->second->GetRooms();
			if (a.size() != b.size()) { mismatchedRooms++; continue; }
			// 窗户属于哪个房间也要原样回来(夜里按房间亮)。
			const size_t windowCount = entry.second->GetWindowInstances().size();
			bool sameWindows = windowCount == other->second->GetWindowInstances().size();
			for (size_t i = 0; sameWindows && i < windowCount; i++) {
				const Room* wa = entry.second->GetWindowRoom(i), * wb = other->second->GetWindowRoom(i);
				sameWindows = (wa == nullptr) == (wb == nullptr) && (!wa || wa->GetAddress() == wb->GetAddress());
				// 碎没碎也要原样回来(存档前每栋楼打碎了第0扇和最后一扇)。
				sameWindows = sameWindows && entry.second->IsWindowBroken(i) == other->second->IsWindowBroken(i);
			}
			if (windowCount > 0 && !(other->second->IsWindowBroken(0) && other->second->IsWindowBroken(windowCount - 1))) sameWindows = false;
			if (windowCount > 2 && other->second->IsWindowBroken(1)) sameWindows = false;
			if (!sameWindows) mismatchedWindows++;
			for (size_t i = 0; i < a.size(); i++) {
				const vector<DecorationInstance>& fa = a[i]->GetFurniture();
				const vector<DecorationInstance>& fb = b[i]->GetFurniture();
				total += fa.size();
				bool same = fa.size() == fb.size();
				for (size_t k = 0; same && k < fa.size(); k++) {
					same = fa[k].assetPath == fb[k].assetPath && fa[k].animPath == fb[k].animPath && fa[k].x == fb[k].x && fa[k].y == fb[k].y && fa[k].z == fb[k].z &&
						fa[k].yaw == fb[k].yaw && fa[k].scaleX == fb[k].scaleX && fa[k].scaleY == fb[k].scaleY && fa[k].scaleZ == fb[k].scaleZ;
				}
				if (!same) mismatchedRooms++;
				// 车位也不重新Layout：数量、几何、可停种类、offRoad标记必须原样回来。
				const vector<ParkingSlot*>& sa = a[i]->GetParkingSlots();
				const vector<ParkingSlot*>& sb = b[i]->GetParkingSlots();
				slotTotal += sa.size();
				bool sameSlots = sa.size() == sb.size();
				for (size_t k = 0; sameSlots && k < sa.size(); k++) {
					if (sa[k]->offRoad) offRoadSlots++;
					sameSlots = sa[k]->centerX == sb[k]->centerX && sa[k]->centerY == sb[k]->centerY && sa[k]->halfWidth == sb[k]->halfWidth &&
						sa[k]->halfDepth == sb[k]->halfDepth && sa[k]->direction == sb[k]->direction && sa[k]->categories == sb[k]->categories &&
						sa[k]->offRoad == sb[k]->offRoad;
				}
				if (!sameSlots) mismatchedSlotRooms++;
			}
		}
		run.Metric("parking slots saved", static_cast<double>(slotTotal), "");
		run.Metric("off-road parking slots saved", static_cast<double>(offRoadSlots), "");
		run.Check(mismatchedWindows == 0, "windows keep their rooms and broken state after a save and load", to_string(mismatchedWindows) + " buildings");
		run.Check(mismatchedSlotRooms == 0, "parking slots (geometry/categories/offRoad) survive the save round trip", to_string(mismatchedSlotRooms) + " rooms differ");
		run.Metric("room furniture pieces", static_cast<double>(total), "");
		run.Check(missingBuildings == 0, "every building comes back for the furniture check");
		run.Check(mismatchedRooms == 0, "room furniture survives the save round trip", to_string(mismatchedRooms) + " rooms differ");
		if (total == 0) run.Note("no furnished rooms in this seed's world (small map without residences?), round trip not exercised");
	}

	// 电梯存读一致：每台电梯的轿厢和门口都回来、互相关联、交互名和各自的选项原样回来(两张选项表分开存，不串)。
	void CheckElevatorRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		// 给第一个门口临时加一条独有的选项，验证门口的选项表单独存读。检查完再还原。
		ElevatorFront* touched = nullptr;
		for (const auto& entry : world.map->GetBuildings()) {
			if (!entry.second->GetElevatorFronts().empty()) { touched = entry.second->GetElevatorFronts()[0]; break; }
		}
		if (!touched) { run.Note("no elevators in this seed's world, elevator round trip not exercised"); return; }
		// 让一台电梯升到两层之间再存档：存档只带所在层；读档应落在该层楼面并静止，不恢复速度或目标。
		ElevatorCabin* movingCabin = nullptr;
		int originalLevel = 0, midLevel = 0;
		float originalZ = 0.f;
		for (const auto& entry : world.map->GetBuildings()) {
			for (ElevatorCabin* cabin : entry.second->GetElevatorCabins()) {
				if (cabin && cabin->GetMaxLevel() - cabin->GetMinLevel() >= 2) {
					movingCabin = cabin;
					break;
				}
			}
			if (movingCabin) break;
		}
		if (movingCabin) {
			originalLevel = movingCabin->GetCurrentLevel();
			originalZ = movingCabin->GetCurrentZ();
			movingCabin->Launch(movingCabin->GetMinLevel());
			for (int i = 0; i < 100000 && movingCabin->IsMoving(); i++) movingCabin->Advance(1.0 / 60.0);
			movingCabin->Launch(movingCabin->GetMaxLevel());
			for (int i = 0; i < 100000 && movingCabin->IsMoving(); i++) {
				movingCabin->Advance(1.0 / 60.0);
				midLevel = movingCabin->GetCurrentLevel();
				if (movingCabin->GetMaxLevel() - movingCabin->GetMinLevel() >= 2 && midLevel > movingCabin->GetMinLevel() && midLevel < movingCabin->GetMaxLevel()) break;
			}
		}
		const string marker = "coretest_front_option";
		touched->AddOption(marker);
		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		touched->RemoveOption(marker);
		if (movingCabin) {
			movingCabin->Launch(originalLevel);
			movingCabin->Advance(3600.0);
			movingCabin->Arrive(originalZ);
		}
		string error;
		Map* loaded = MapSaveCodec::Load(archive, error);
		run.Check(loaded != nullptr, "map loads back for the elevator check", error);
		if (!loaded) return;
		size_t elevators = 0, mismatched = 0;
		size_t movingChecked = 0, movingMismatched = 0;
		for (const auto& entry : world.map->GetBuildings()) {
			auto other = loaded->GetBuildings().find(entry.first);
			if (other == loaded->GetBuildings().end()) continue;
			const vector<ElevatorCabin*>& ca = entry.second->GetElevatorCabins();
			const vector<ElevatorFront*>& fa = entry.second->GetElevatorFronts();
			const vector<ElevatorCabin*>& cb = other->second->GetElevatorCabins();
			const vector<ElevatorFront*>& fb = other->second->GetElevatorFronts();
			if (ca.size() != cb.size() || fa.size() != fb.size()) { mismatched++; continue; }
			for (size_t k = 0; k < ca.size(); k++) {
				elevators++;
				vector<string> frontOptions = fa[k]->GetOptions();
				if (fa[k] == touched) frontOptions.push_back(marker);
				bool same = ca[k]->GetInteractName() == cb[k]->GetInteractName() && ca[k]->GetOptions() == cb[k]->GetOptions() &&
					fa[k]->GetInteractName() == fb[k]->GetInteractName() && frontOptions == fb[k]->GetOptions() &&
					cb[k]->GetFront() == fb[k] && fb[k]->GetCabin() == cb[k] &&
					loaded->FindElevatorCabinByName(cb[k]->GetInteractName()) == cb[k] &&
					loaded->FindElevatorFrontByName(fb[k]->GetInteractName()) == fb[k];
				if (ca[k] == movingCabin) {
					movingChecked++;
					const float floorZ = other->second->GetFloorWorldZ(midLevel);
					const bool stationaryAtFloor = cb[k]->GetCurrentLevel() == midLevel && !cb[k]->IsMoving() &&
						cb[k]->GetTargetLevel() == midLevel && cb[k]->GetVelocity() == 0.f &&
						fabsf(cb[k]->GetCurrentZ() - floorZ) < 1e-4f;
					if (!stationaryAtFloor) movingMismatched++;
				}
				if (!same) mismatched++;
			}
		}
		run.Metric("elevators saved", static_cast<double>(elevators), "");
		run.Check(mismatched == 0, "elevator cabins and fronts (names, options, pairing) survive the save round trip", to_string(mismatched) + " differ");
		if (movingCabin) {
			run.Check(movingChecked == 1 && movingMismatched == 0 && midLevel > movingCabin->GetMinLevel() && midLevel < movingCabin->GetMaxLevel(),
				"mid-trip save keeps only the real-time floor: load is stationary on that floor, not the old target/height");
		}
		else {
			run.Note("no elevator spanning three or more floors, mid-trip save check not exercised");
		}
		delete loaded;
	}

	// 地上的物品存读一致：房间里的普通物品和固定物品(Room::assets)、室外的物品(Player::worldAssets)连同地面摆位、
	// 选项、scriptStarted都要原样回来。读地图段不会重建房间物品(读档不Layout)，物品全靠player段恢复。
	void CheckGroundAssetRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		// 造一点"用过"的状态：给一件固定物品加选项并标成脚本已启动；往室外放一件物品。检查完再还原。
		Asset* touched = nullptr;
		for (const auto& entry : world.map->GetBuildings()) {
			for (Room* room : entry.second->GetRooms()) {
				for (const auto& [name, asset] : room->GetAssets()) if (asset->IsFixture() && !touched) touched = asset;
			}
		}
		const bool touchedStarted = touched ? touched->IsScriptStarted() : false;
		if (touched) { touched->AddOption("coretest option"); touched->SetScriptStarted(true); }
		Asset* outdoor = world.player->CreateAsset("asset_burger");
		AssetGround outdoorGround;
		outdoorGround.x = 12.5f; outdoorGround.y = 34.25f; outdoorGround.z = 0.75f;
		outdoorGround.pitch = 5.f; outdoorGround.yaw = -120.f; outdoorGround.roll = 15.f;
		if (outdoor && !world.player->AddWorldAsset(outdoor, outdoorGround)) { world.player->DestroyAsset(outdoor); outdoor = nullptr; }

		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		PlayerSaveCodec::Save(*world.player, *world.map, archive);
		string error;
		Map* loaded = MapSaveCodec::Load(archive, error);
		run.Check(loaded != nullptr, "map loads back for the ground asset check", error);
		Player* player2 = nullptr;
		if (loaded) {
			size_t before = 0;
			for (const auto& entry : loaded->GetBuildings()) for (Room* room : entry.second->GetRooms()) before += room->GetAssets().size();
			run.Check(before == 0, "loading the map section alone does not re-create room assets", to_string(before));
			player2 = PlayerSaveCodec::Load(archive, *loaded, error);
			run.Check(player2 != nullptr, "player section loads back with the room assets", error);
		}
		if (loaded && player2) {
			auto sameGround = [](const AssetGround& a, const AssetGround& b) {
				return a.x == b.x && a.y == b.y && a.z == b.z && a.pitch == b.pitch && a.yaw == b.yaw && a.roll == b.roll && a.restOnBottom == b.restOnBottom;
			};
			auto sameAsset = [&](const Asset* a, const Asset* b) {
				if (a->GetName() != b->GetName() || a->GetType() != b->GetType() || a->GetCount() != b->GetCount()) return false;
				if (a->IsFixture() != b->IsFixture() || a->GetMobility() != b->GetMobility() || a->IsTwoHanded() != b->IsTwoHanded()
					|| a->GetAssetPath() != b->GetAssetPath() || a->GetAnimPath() != b->GetAnimPath()) return false;
				float ax = 0.f, ay = 0.f, az = 0.f, bx = 0.f, by = 0.f, bz = 0.f;
				a->GetMeshScale3(ax, ay, az); b->GetMeshScale3(bx, by, bz);
				if (ax != bx || ay != by || az != bz) return false;
				if (!sameGround(a->GetGround(), b->GetGround())) return false;
				if (a->GetOptions() != b->GetOptions() || a->IsScriptStarted() != b->IsScriptStarted()) return false;
				if ((a->GetScript() != nullptr) != (b->GetScript() != nullptr)) return false;
				return true;
			};
			size_t total = 0, fixtures = 0, differing = 0;
			string firstBad;
			for (const auto& entry : world.map->GetBuildings()) {
				auto other = loaded->GetBuildings().find(entry.first);
				if (other == loaded->GetBuildings().end() || other->second->GetRooms().size() != entry.second->GetRooms().size()) { differing++; continue; }
				for (size_t i = 0; i < entry.second->GetRooms().size(); i++) {
					const auto& a = entry.second->GetRooms()[i]->GetAssets();
					const auto& b = other->second->GetRooms()[i]->GetAssets();
					total += a.size();
					bool same = a.size() == b.size();
					for (const auto& [name, asset] : a) {
						if (asset->IsFixture()) fixtures++;
						auto found = b.find(name);
						if (found == b.end() || !sameAsset(asset, found->second)) { same = false; if (firstBad.empty()) firstBad = name; }
					}
					if (!same) differing++;
				}
			}
			run.Metric("room assets saved", static_cast<double>(total), "");
			run.Metric("room fixtures saved", static_cast<double>(fixtures), "");
			run.Check(differing == 0, "room assets (movable and fixtures) survive the save round trip with their ground placement", to_string(differing) + " rooms differ, first: " + firstBad);
			if (touched) {
				Asset* back = loaded->FindAssetByName(touched->GetName());
				run.Check(back && back->IsScriptStarted() && back->GetOptions() == touched->GetOptions(), "a fixture's options and scriptStarted survive the round trip");
			}
			if (outdoor) {
				auto found = player2->GetWorldAssets().find(outdoor->GetName());
				run.Check(found != player2->GetWorldAssets().end() && sameAsset(outdoor, found->second.asset), "an outdoor asset survives the round trip with its ground placement");
			}
			if (total == 0) run.Note("no room assets in this seed's world, round trip not exercised");
		}

		if (touched) { touched->RemoveOption("coretest option"); touched->SetScriptStarted(touchedStarted); }
		if (outdoor) world.player->DestroyAsset(world.player->RemoveWorldAsset(outdoor->GetName()));

		// 双手物品的两个手槽在存档里只写一份，读档仍要还原成同一个Asset指针。
		Player handPlayer;
		handPlayer.Init();
		if (Asset* handBed = handPlayer.CreateAsset("asset_bed_single_a")) {
			if (handPlayer.AddByPath("right", handBed) && handPlayer.GetLeftHand() == handBed && handPlayer.GetRightHand() == handBed) {
				SaveArchive handArchive;
				MapSaveCodec::Save(*world.map, handArchive);
				PlayerSaveCodec::Save(handPlayer, *world.map, handArchive);
				string handError;
				Map* handMap = MapSaveCodec::Load(handArchive, handError);
				Player* handLoaded = handMap ? PlayerSaveCodec::Load(handArchive, *handMap, handError) : nullptr;
				run.Check(handLoaded && handLoaded->GetLeftHand() && handLoaded->GetLeftHand() == handLoaded->GetRightHand()
					&& handLoaded->GetLeftHand()->IsTwoHanded(),
					"a two-handed item survives save/load as one Asset referenced by both hand slots", handError);
				delete handLoaded;
				delete handMap;
			}
			handPlayer.RemoveByPath("right");
			handPlayer.DestroyAsset(handBed);
		}
	}

	// 清醒度(暂定逻辑，全体市民都有，只有玩家正在操控的市民扣)：分时段下降、睡眠时长公式、掉到0强制睡16小时、睡着不掉、醒来回满、
	// 放手后不扣而是按每小时kSleepRecoverPerHour惰性恢复(重新操控时一次补算)、马上切回来不变。
	// 会把世界往前推几十个小时，放在套件最后跑。
	void CheckSleepiness(TestWorld& world) {
		TestRun& run = TestRun::Get();
		auto close = [](double a, double b) { return fabs(a - b) < 1e-6; };
		run.Check(close(Citizen::SleepinessDrop(Time(2100, 1, 1, 10, 0, 0), 3600.0), 0.02) &&
			close(Citizen::SleepinessDrop(Time(2100, 1, 1, 2, 0, 0), 3600.0), 0.03),
			"sleepiness drops 2% per hour by day (6-24) and 3% per hour at night (0-6)");
		run.Check(close(Citizen::SleepinessDrop(Time(2100, 1, 1, 23, 0, 0), 7200.0), 0.05) &&
			close(Citizen::SleepinessDrop(Time(2100, 1, 1, 5, 30, 0), 3600.0), 0.025) &&
			close(Citizen::SleepinessDrop(Time(2100, 1, 1, 0, 0, 0), 86400.0), 0.54),
			"a span that crosses midnight or 6:00 is split between the two rates",
			to_string(Citizen::SleepinessDrop(Time(2100, 1, 1, 0, 0, 0), 86400.0)));
		run.Check(Citizen::SleepHoursFor(1.f) == 0.0 && Citizen::SleepHoursFor(0.9f) == 0.0 && Citizen::SleepHoursFor(0.8f) == 0.0,
			"above 80% sleepiness nobody can sleep (0 hours)");
		run.Check(close(Citizen::SleepHoursFor(0.68f), 7.5) && close(Citizen::SleepHoursFor(0.5f), 12.0) && close(Citizen::SleepHoursFor(0.f), 16.0),
			"sleep hours follow 20-1/(0.0025x): 16 hours awake -> 7.5h, 50% -> 12h, 0% -> 16h",
			to_string(Citizen::SleepHoursFor(0.68f)) + " / " + to_string(Citizen::SleepHoursFor(0.5f)) + " / " + to_string(Citizen::SleepHoursFor(0.f)));

		Citizen* citizen = nullptr;
		for (Citizen* candidate : world.populace->GetCitizens()) if (candidate && candidate->IsActive()) { citizen = candidate; break; }
		if (!citizen) return;
		run.Check(close(citizen->GetSleepiness(), 1.0) && !citizen->IsSleeping() && citizen->GetSleepHoursNeeded() == 0.0,
			"every citizen starts fully awake and does not need sleep");

		WorldDomains domains;
		domains.map = world.map; domains.populace = world.populace; domains.society = world.society; domains.industry = world.industry;
		domains.traffic = world.traffic; domains.story = world.story; domains.player = world.player; domains.polit = world.polit;
		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
		int forcedForControlled = 0;
		string forcedHour;
		WorldStepHooks hooks;
		hooks.controlledCitizen = citizen;
		hooks.onCitizenChanges = [&](Citizen* who, const vector<Change*>& changes) {
			for (Change* change : changes) {
				if (const PlayerSleepChange* sleep = ChangeCast<PlayerSleepChange>(change)) {
					if (who == citizen) { forcedForControlled++; forcedHour = sleep->GetHour(); }
				}
			}
		};
		auto stepOneHour = [&] {
			Time next = *world.player->GetTime();
			next.AddHours(1);
			world.player->SetTime(next);
			WorldStep::TickPopulace(domains, false, request, hooks);
		};

		// 刚开始操控的那一步只把清醒度结算到现在(补算没被操控期间的恢复)，不扣。
		stepOneHour();
		run.Check(close(citizen->GetSleepiness(), 1.0), "the first step after taking control only settles sleepiness");
		// 醒着：只降不升，降到0被强制睡下，Core给玩家操控的市民发一条带16小时的player_sleep。
		int hoursAwake = 0;
		bool monotonic = true;
		float previous = citizen->GetSleepiness();
		while (hoursAwake < 80 && !citizen->IsSleeping()) {
			stepOneHour();
			hoursAwake++;
			if (!citizen->IsSleeping() && citizen->GetSleepiness() > previous + 1e-6f) monotonic = false;
			previous = citizen->GetSleepiness();
		}
		run.Metric("hours awake before forced sleep", hoursAwake, "h");
		run.Check(monotonic, "sleepiness only goes down while awake");
		// 从100%掉到0：全按白天算要50小时，全按夜里算要34小时。
		run.Check(citizen->IsSleeping() && hoursAwake >= 34 && hoursAwake <= 50, "sleepiness reaching 0 forces the citizen to sleep", to_string(hoursAwake) + " hours awake");
		run.Check(forcedForControlled == 1 && forcedHour == to_string(Citizen::kForcedSleepHours), "Core sends the controlled citizen one player_sleep of 16 hours",
			to_string(forcedForControlled) + " sent, hour=" + forcedHour);

		// 睡着：不掉清醒度、不重复强制；睡满16小时醒来回满。
		bool stayedAsleep = true;
		for (int hour = 0; hour < 15; hour++) {
			stepOneHour();
			if (!citizen->IsSleeping() || citizen->GetSleepiness() > 0.f) stayedAsleep = false;
		}
		run.Check(stayedAsleep && forcedForControlled == 1, "a sleeping citizen stays asleep for the whole 16 hours and is not forced again");
		stepOneHour();
		stepOneHour();
		run.Check(!citizen->IsSleeping() && citizen->GetSleepiness() >= 0.96f, "after the sleep ends the citizen wakes up fully rested", to_string(citizen->GetSleepiness()));

		// 再醒着操控10小时，让清醒度离满有一段距离。
		for (int hour = 0; hour < 10; hour++) stepOneHour();
		const float released = citizen->GetSleepiness();

		// 马上切到别人再切回来(同一时刻，A->B->A)：清醒度不变。
		Citizen* other = nullptr;
		for (Citizen* candidate : world.populace->GetCitizens()) if (candidate && candidate->IsActive() && candidate != citizen) { other = candidate; break; }
		if (other) {
			hooks.controlledCitizen = other;
			WorldStep::TickPopulace(domains, false, request, hooks);
			hooks.controlledCitizen = citizen;
			WorldStep::TickPopulace(domains, false, request, hooks);
			run.Check(close(citizen->GetSleepiness(), released), "switching away and straight back does not change sleepiness",
				to_string(released) + " -> " + to_string(citizen->GetSleepiness()));
		}

		// 放手的市民不扣清醒度，也不会被强制睡觉；恢复是惰性的，放手期间数值停在原处。
		hooks.controlledCitizen = nullptr;
		for (int hour = 0; hour < 3; hour++) stepOneHour();
		run.Check(citizen->GetSleepiness() == released && !citizen->IsSleeping() && forcedForControlled == 1,
			"a citizen who is not being controlled loses no sleepiness and is never forced to sleep", to_string(citizen->GetSleepiness()));
		// 重新操控：一次补算放手以来(3小时+这一步1小时)的恢复。
		hooks.controlledCitizen = citizen;
		stepOneHour();
		const double recovered = min(1.0, released + 4 * Citizen::kSleepRecoverPerHour);
		run.Check(fabs(citizen->GetSleepiness() - recovered) < 1e-4, "taking control again recovers sleepiness for the hours spent uncontrolled",
			to_string(released) + " -> " + to_string(citizen->GetSleepiness()) + ", expected " + to_string(recovered));
		// 之后接着往下掉。
		const float retaken = citizen->GetSleepiness();
		stepOneHour();
		run.Check(citizen->GetSleepiness() < retaken, "sleepiness goes down again once the citizen is controlled again");
	}

	// 房间局部系的约定自洽：局部yaw 0度朝向 = 局部+v方向在世界里的方向(家具"正面朝向+v")。
	void CheckRoomYawConvention(TestWorld& world) {
		TestRun& run = TestRun::Get();
		size_t rooms = 0, bad = 0;
		int badByFace[8] = { 0 }, totalByFace[8] = { 0 };
		for (const auto& entry : world.map->GetBuildings()) {
			for (Room* room : entry.second->GetRooms()) {
				pair<float, float> a = room->LocalToWorld(0.f, 0.f), b = room->LocalToWorld(0.f, 1.f);
				float fx = b.first - a.first, fy = b.second - a.second;
				const float length = sqrtf(fx * fx + fy * fy);
				if (length < 1e-6f) continue;
				const float yaw = room->LocalYawToWorld(0.f);
				const float dot = (fx * cosf(yaw) + fy * sinf(yaw)) / length;
				const int face = static_cast<int>(room->GetDirection()) & 7;
				rooms++; totalByFace[face]++;
				if (dot < 0.99f) { bad++; badByFace[face]++; }
			}
		}
		string detail;
		for (int i = 0; i < 8; i++) if (totalByFace[i]) detail += " face" + to_string(i) + ":" + to_string(badByFace[i]) + "/" + to_string(totalByFace[i]);
		run.Check(bad == 0, "room local yaw 0 faces local +v in world space", to_string(bad) + "/" + to_string(rooms) + " rooms off;" + detail);
	}

	void CheckSocietyRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		SaveArchive first;
		SocietySaveCodec::Save(*world.society, *world.map, *world.populace, first);
		string error;
		// 读档会把市民的Job重新指向新建的岗位，所以放在最后做。
		Society* restored = SocietySaveCodec::Load(first, *world.map, *world.populace, {}, error);
		run.Check(restored != nullptr, "society section loads back", error);
		if (!restored) return;
		SaveArchive second;
		SocietySaveCodec::Save(*restored, *world.map, *world.populace, second);
		run.Check(restored->GetLedger().Total() == 0, "restored ledger total is zero");
		run.Check(restored->GetLedger().CitizensTotal() == world.society->GetLedger().CitizensTotal(), "restored citizens funds match");
		run.Check(restored->GetLedger().OrganizationsTotal() == world.society->GetLedger().OrganizationsTotal(), "restored organization funds match");
		run.Check(restored->GetOrganizations().size() == world.society->GetOrganizations().size(), "organization count survives the round trip");

		const vector<uint8_t>& da = first.Find(SAVE_SECTION_SOCIETY)->data;
		const vector<uint8_t>& db = second.Find(SAVE_SECTION_SOCIETY)->data;
		size_t diff = 0;
		while (diff < da.size() && diff < db.size() && da[diff] == db[diff]) diff++;
		const size_t ledgerBytes = 8 + 8 + 4 + 4 + 12 * (world.society->GetLedger().GetCitizenBalances().size() + world.society->GetLedger().GetOrganizationBalances().size());
		const bool ledgerSame = da.size() >= ledgerBytes && db.size() >= ledgerBytes && equal(da.end() - ledgerBytes, da.end(), db.end() - ledgerBytes);
		run.Check(ledgerSame, "society ledger bytes round trip identical", "first difference at " + to_string(diff) + "/" + to_string(da.size()));
		run.Note(string("society section whole-section identical=") + (da == db ? "yes" : "no (mod name counters)"));
	}

	// 政治域：先举行一次选举让执政党/权力/政策值有内容，再存-读-存，字节必须一致，关键字段读回相同。
	void CheckPolitRoundTrip(TestWorld& world) {
		TestRun& run = TestRun::Get();
		if (!world.polit) return;
		world.polit->HoldElection(*world.player->GetTime());
		SaveArchive first;
		PolitSaveCodec::Save(*world.polit, *world.populace, first);
		string error;
		Polit* restored = PolitSaveCodec::Load(first, *world.map, *world.populace, *world.society, error);
		world.society->BindPolicy(&world.polit->GetPolicy()); // Load把Society绑到了新Polit，绑回原来的
		run.Check(restored != nullptr, "polit section loads back", error);
		if (!restored) return;
		SaveArchive second;
		PolitSaveCodec::Save(*restored, *world.populace, second);
		run.Check(first.Find(SAVE_SECTION_POLIT)->data == second.Find(SAVE_SECTION_POLIT)->data, "polit section round trips byte-identical");
		run.Check(restored->GetParties().size() == world.polit->GetParties().size(), "party count survives the round trip");
		bool same = true;
		for (const Party* party : world.polit->GetParties()) {
			const Party* other = restored->FindParty(party->GetId());
			if (!other || other->members != party->members || other->leader != party->leader || other->terms != party->terms ||
				other->ruling != party->ruling || other->meetingAddress != party->meetingAddress || other->powers != party->powers) same = false;
		}
		run.Check(same, "party members/leader/terms/ruling/meeting room/powers survive the round trip");
		const GovernmentPolicy& a = world.polit->GetPolicy();
		const GovernmentPolicy& b = restored->GetPolicy();
		run.Check(a.corporateTaxPercent == b.corporateTaxPercent && a.incomeTaxPercent == b.incomeTaxPercent &&
			a.pension == b.pension && a.immigrationTargetRatio == b.immigrationTargetRatio, "policy values survive the round trip");
		run.Check(world.society->GetPolicy().corporateTaxPercent == a.corporateTaxPercent, "society reads the policy owned by the polit domain");
	}

	void CheckRandomRestore(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const SaveArchive archive = SaveGame::BuildArchive(ToSaveWorld(world));
		const bool hasRandom = archive.Find(SAVE_SECTION_RANDOM) != nullptr;
		run.Check(hasRandom, "archive contains the world.random section");
		const vector<RandomRegistry::Entry> before = RandomRegistry::Snapshot();
		// 存档时已有的每一条流(域流和mod流)都往前抽几下，再用存档里的状态覆盖，应该全部回到抽之前的状态。
		// (2026-11-29以前只抽了一条存档之后才新建的流，比较又只看存档里的流，RestoreRandom什么都不做也能通过。)
		for (const RandomRegistry::Entry& entry : before) {
			RandomStream* stream = nullptr;
			if (entry.key.rfind("domain:", 0) == 0) stream = RandomRegistry::GetDomainStream(entry.key.substr(7));
			else if (entry.key.rfind("mod:", 0) == 0) stream = RandomRegistry::GetModStream(entry.key.substr(4));
			if (stream) for (int k = 0; k < 7; k++) stream->NextU64();
		}
		auto countMoved = [&before]() {
			int moved = 0;
			for (const RandomRegistry::Entry& now : RandomRegistry::Snapshot()) {
				for (const RandomRegistry::Entry& entry : before) {
					if (now.key == entry.key && !equal(begin(entry.state), end(entry.state), begin(now.state))) moved++;
				}
			}
			return moved;
		};
		const int perturbed = countMoved();
		run.Check(!before.empty() && perturbed == static_cast<int>(before.size()), "every stream in the snapshot was advanced before restoring",
			to_string(perturbed) + "/" + to_string(before.size()));
		string error;
		run.Check(SaveGame::RestoreRandom(archive, error), "RestoreRandom accepts a complete random section", error);
		const int mismatched = countMoved();
		run.Check(mismatched == 0, "RestoreRandom puts every saved stream back at its saved position", to_string(mismatched) + " streams");

		SaveArchive truncated = archive;
		if (const SaveSection* section = truncated.Find(SAVE_SECTION_RANDOM)) {
			SaveSection shorter = *section;
			shorter.data.resize(shorter.data.size() - 1);
			truncated.SetSection(move(shorter));
		}
		run.Check(!SaveGame::RestoreRandom(truncated, error), "RestoreRandom rejects a truncated random section", error);
		SaveArchive extra = archive;
		if (const SaveSection* section = extra.Find(SAVE_SECTION_RANDOM)) {
			SaveSection longer = *section;
			longer.data.push_back(0);
			extra.SetSection(move(longer));
		}
		error.clear();
		run.Check(!SaveGame::RestoreRandom(extra, error), "RestoreRandom rejects a random section with trailing bytes", error);
	}
}

namespace {
	// 音乐音轨(Core/player/music)：操作语义、post和music change两个入口、resource_paths里的中文文件名、player段存读。
	void CheckMusic(TestWorld& world) {
		TestRun& run = TestRun::Get();

		MusicTracks tracks;
		run.Check(!tracks.Play("bgm", "", false).empty() && !tracks.Pause("none").empty() && !tracks.Apply("jump", "bgm", "", false, 0).empty(),
			"music: play without asset / unknown track / unknown op fail");
		run.Check(tracks.Play("bgm", "a.mp3", true).empty(), "music: play creates a track");
		const MusicTracks::Track* track = tracks.Find("bgm");
		const uint64_t firstGeneration = track ? track->generation : 0;
		run.Check(track && track->asset == "a.mp3" && track->loop && !track->paused && track->position == 0.0, "music: a new track starts at 0, looping as asked");
		tracks.Report("bgm", 30.0, 100.0, MusicTracks::Status::Playing);
		run.Check(tracks.Pause("bgm").empty() && tracks.Find("bgm")->paused && tracks.Find("bgm")->generation == firstGeneration,
			"music: pause keeps the generation (UE pauses in place)");
		run.Check(tracks.Seek("bgm", 500.0).empty() && tracks.Find("bgm")->position == 100.0 && tracks.Find("bgm")->paused
			&& tracks.Find("bgm")->generation != firstGeneration, "music: seek clamps to the duration, keeps pause, bumps the generation");
		tracks.Report("bgm", 100.0, 100.0, MusicTracks::Status::Ended);
		run.Check(tracks.Seek("bgm", 10.0).empty() && tracks.Find("bgm")->status == MusicTracks::Status::Playing, "music: seeking an ended track plays it again");
		run.Check(string(MusicTracks::StatusName(MusicTracks::Status::Playing, true)) == "paused", "music: a paused playing track reports paused");
		run.Check(tracks.Play("other", "b.mp3", false).empty() && tracks.Stop("bgm").empty() && !tracks.Find("bgm") && tracks.Find("other"),
			"music: tracks are independent and stop removes only its own track");

		// 请求入口：Post/Get "music track"
		Player& player = *world.player;
		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
		JsonValue play(DATA_OBJECT);
		play["track"] = "coretest_post"; play["op"] = "play"; play["asset"] = "x.ogg"; play["loop"] = true;
		const bool playOk = request.Post("music track", play) == RequestStatus::Ok;
		JsonValue status(DATA_OBJECT);
		status["track"] = "coretest_post";
		const bool statusOk = request.Get("music track", status) == RequestStatus::Ok;
		run.Check(playOk && statusOk && request.GetResponse()["asset"].AsString() == "x.ogg"
			&& request.GetResponse()["state"].AsString() == "loading" && request.GetResponse()["loop"].AsBool(), "music request: play then get the track");
		JsonValue seek(DATA_OBJECT);
		seek["track"] = "coretest_post"; seek["op"] = "seek"; seek["position"] = 12.5;
		run.Check(request.Post("music track", seek) == RequestStatus::Ok && player.GetMusic().Find("coretest_post")->position == 12.5, "music request: seek");
		run.Check(player.GetMusic().Find("coretest_post")->category.empty() && request.GetResponse()["category"].AsString().empty(),
			"music request: a track played outside the phone is a world sound (empty category)");
		// 声音类别：手机调app期间(RequestSourceScope标成手机)发的play，音轨类别是phone；作用域结束后恢复成世界。
		{
			RequestSourceScope phoneScope(&request, kRequestSourcePhone);
			JsonValue phonePlay(DATA_OBJECT);
			phonePlay["track"] = "coretest_phone"; phonePlay["op"] = "play"; phonePlay["asset"] = "p.ogg";
			run.Check(request.Post("music track", phonePlay) == RequestStatus::Ok && player.GetMusic().Find("coretest_phone")
				&& player.GetMusic().Find("coretest_phone")->category == kRequestSourcePhone, "music request: a track played by the phone is a phone sound");
		}
		JsonValue worldPause(DATA_OBJECT);
		worldPause["track"] = "coretest_phone"; worldPause["op"] = "pause";
		run.Check(request.GetSource().empty() && request.Post("music track", worldPause) == RequestStatus::Ok
			&& player.GetMusic().Find("coretest_phone")->category == kRequestSourcePhone,
			"music request: the source scope ends with its block, and pausing does not change a track's category");
		JsonValue bad(DATA_OBJECT);
		bad["track"] = "coretest_none"; bad["op"] = "pause";
		run.Check(request.Post("music track", bad) == RequestStatus::NotFound && !request.GetResponse()["error"].AsString().empty(),
			"music request: pausing a missing track is 404 with an error");

		// change入口：Player::ApplyChange求值各字段表达式再执行(脚本JSON解析只是字段一一对应，Script::BuildChanges是私有的)
		ChangeKind kind;
		run.Check(FindChangeKind("music", kind) && kind == ChangeKind::Music && !FindChangeKind("play_bgm", kind), "music change: \"music\" replaces play_bgm/stop_bgm");
	MusicChange playChange("\"coretest_change\"", "\"play\"", "\"/Game/Asset/Core/Sound/none\"", "true", "");
		MusicChange seekChange("\"coretest_change\"", "\"seek\"", "", "", "3+4");
		ScriptContext context;
		run.Check(player.ApplyChange(&playChange, context) && player.ApplyChange(&seekChange, context), "music change: handled by Player");
		const MusicTracks::Track* changed = player.GetMusic().Find("coretest_change");
	run.Check(changed && changed->asset == "/Game/Asset/Core/Sound/none" && changed->loop && changed->position == 7.0, "music change: play + seek expression applied");

		// player段存读：音轨回来，进度保持，generation换新(UE看到就从进度接着放)
		player.GetMusic().Pause("coretest_post");
		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		PlayerSaveCodec::Save(player, *world.map, archive);
		string error;
		Map* loaded = MapSaveCodec::Load(archive, error);
		Player* player2 = loaded ? PlayerSaveCodec::Load(archive, *loaded, error) : nullptr;
		run.Check(player2 != nullptr, "music: player section loads back", error);
		if (player2) {
			const MusicTracks::Track* back = player2->GetMusic().Find("coretest_post");
			const MusicTracks::Track* original = player.GetMusic().Find("coretest_post");
			run.Check(back && original && back->asset == "x.ogg" && back->loop && back->paused && back->position == 12.5,
				"music: a track survives the round trip (asset/loop/paused/position)");
			run.Check(player2->GetMusic().GetTracks().size() == player.GetMusic().GetTracks().size(), "music: every track is saved");
			const MusicTracks::Track* phoneBack = player2->GetMusic().Find("coretest_phone");
			run.Check(phoneBack && phoneBack->category == kRequestSourcePhone && back && back->category.empty(), "music: a track's sound category survives the round trip");
			SaveArchive again;
			MapSaveCodec::Save(*loaded, again);
			PlayerSaveCodec::Save(*player2, *loaded, again);
			const SaveSection* before = archive.Find(SAVE_SECTION_PLAYER);
			const SaveSection* after = again.Find(SAVE_SECTION_PLAYER);
			run.Check(before && after && before->data == after->data, "music: the player section saves back byte for byte");
		}
		delete player2;
		delete loaded;
		player.GetMusic().Stop("coretest_post");
		player.GetMusic().Stop("coretest_change");
		player.GetMusic().Stop("coretest_phone");

		// resource_paths里的中文文件名(Forever_UE/Resource/Audio/Music下两首测试mp3)：列出来是UTF-8，按名字能找到真实文件。
		const vector<string> files = Config::ListResourceFiles("Music", { "mp3", ".WAV", "ogg" });
		const string moon = "\xE5\x86\xB0\xE5\xBF\x83\xE6\x9C\x88\xE5\x85\x89.mp3"; // 冰心月光.mp3
		const bool listed = find(files.begin(), files.end(), moon) != files.end();
		run.Check(listed && is_sorted(files.begin(), files.end()), "resource files: the UTF-8 Chinese mp3 name is listed (sorted)",
			to_string(files.size()) + " files");
		const string path = Config::GetResourceFilePath(moon);
		error_code ec;
		run.Check(!path.empty() && filesystem::exists(Utf8ToPath(path), ec), "resource files: the listed name resolves to an existing file", path);
		JsonValue list(DATA_OBJECT);
		list["folder"] = "Music";
		JsonValue extensions(DATA_ARRAY);
		extensions.append(JsonValue("mp3"));
		list["extensions"] = extensions;
		run.Check(request.Get("resource files", list) == RequestStatus::Ok && request.GetResponse()["files"].size() == files.size(), "resource files request");
	}
}

namespace {
	// 短信(Core/player/sms.md)：SmsStore的会话分组/未读/回复规则/上限、receive_sms与党首事件的匹配和local字段、
	// 手机用的sms post、player段存读逐字节一致，以及短信app的纯逻辑。send_sms的JSON解析由sample.script在建世界时覆盖。
	void CheckSms(TestWorld& world) {
		TestRun& run = TestRun::Get();
		{
			SmsStore store;
			const Time t1(2026, 1, 1, 8, 0), t2(2026, 1, 1, 9, 0);
			const int64_t first = store.Send("A", "P", "hi", { "yes", "no" }, "leader", "story.main", t1);
			const int64_t second = store.Send("B", "P", "yo", {}, "", "", t2);
			const vector<SmsStore::Thread> threads = store.Threads("P");
			run.Check(threads.size() == 2 && threads[0].other == "B" && threads[1].other == "A", "sms: threads are grouped by the other side, newest first");
			run.Check(threads.size() == 2 && threads[0].unread == 1 && !threads[0].pending && threads[1].pending, "sms: unread count and pending reply per thread");
			run.Check(store.Unread("P") == 2 && store.Unread("A") == 0, "sms: unread counts only messages received");
			vector<SmsDelivery> deliveries = store.ConsumeDeliveries();
			run.Check(deliveries.size() == 2 && deliveries[0].id == first && deliveries[0].extraScript.empty() && store.ConsumeDeliveries().empty(),
				"sms: every send queues one delivery, consumed once");
			run.Check(!store.Reply(second, 0, "P", t2).empty(), "sms: a message without options cannot be replied");
			run.Check(!store.Reply(first, 2, "P", t2).empty(), "sms: an out-of-range option is rejected");
			run.Check(!store.Reply(first, 0, "B", t2).empty(), "sms: only the recipient can reply");
			const uint64_t changesBefore = store.ChangeCount();
			int64_t replyId = -1;
			run.Check(store.Reply(first, 1, "P", t2, &replyId).empty() && replyId > second, "sms: the recipient replies with an option");
			const SmsMessage* reply = store.Find(replyId);
			run.Check(reply && reply->from == "P" && reply->to == "A" && reply->content == "no" && reply->replyTo == first && reply->label == "leader",
				"sms: the reply goes back to the sender with the option text and label");
			run.Check(store.Find(first) && store.Find(first)->reply == 1 && store.ChangeCount() > changesBefore, "sms: the original records the chosen option");
			deliveries = store.ConsumeDeliveries();
			run.Check(deliveries.size() == 1 && deliveries[0].id == replyId && deliveries[0].extraScript == "story.main",
				"sms: the reply is delivered to the script that sent the original");
			run.Check(!store.Reply(first, 0, "P", t2).empty(), "sms: a message can be replied only once");
			run.Check(store.Threads("P").size() == 2 && !store.Threads("P")[1].pending && store.Conversation("P", "A").size() == 2,
				"sms: after replying the thread is no longer pending");
			run.Check(store.MarkRead("P", "B") == 1 && store.Unread("P") == 0, "sms: marking a thread read clears its unread count");
			for (int i = 0; i < static_cast<int>(SmsStore::kMaxMessages) + 5; i++) store.Send("C", "D", to_string(i), {}, "", "", t2);
			run.Check(store.GetMessages().size() == SmsStore::kMaxMessages && store.GetMessages().back().content == to_string(SmsStore::kMaxMessages + 4),
				"sms: the store keeps at most kMaxMessages, dropping the oldest");
		}
		{
			// 待回复短信不能被NPC群发挤掉；回复完成后才回到普通可淘汰状态。
			SmsStore store;
			const Time t(2026, 1, 1, 8, 0);
			const int64_t pending = store.Send("A", "P", "choose", { "yes", "no" }, "leader", "story.main", t);
			for (int i = 0; i < static_cast<int>(SmsStore::kMaxMessages) + 5; i++) store.Send("B", "Q", "talk", {}, "", "", t);
			run.Check(store.GetMessages().size() == SmsStore::kMaxMessages && store.Find(pending) && store.Find(pending)->reply < 0,
				"sms: trimming keeps a message that still waits for the player's reply");
			int64_t replyId = -1;
			run.Check(store.Reply(pending, 0, "P", t, &replyId).empty() && store.Find(replyId), "sms: a protected pending message is still replyable");
			run.Check(store.GetMessages().size() == SmsStore::kMaxMessages && !store.Find(pending),
				"sms: after replying, the old message is evictable again");
		}
		{
			ScriptContext context;
			ReceiveSmsEvent runtime("A", "P", "leader", "no", 3, 1, 1, "hi");
			ReceiveSmsEvent any, byLabel("", "", "\"leader\""), otherLabel("", "", "\"bribe\""), byFrom("\"A\"");
			run.Check(any.Match(&runtime, context) && byLabel.Match(&runtime, context) && !otherLabel.Match(&runtime, context) && byFrom.Match(&runtime, context),
				"receive_sms filters by from/to/label, empty means any");
			int option = -9; string original;
			runtime.GetLocalValue("option", [&](const ValueType& value) { option = ToInt(value); });
			runtime.GetLocalValue("original", [&](const ValueType& value) { original = ToString(value); });
			run.Check(option == 1 && original == "hi", "receive_sms exposes $$local.option and $$local.original");
			PartyLeaderEvent elected(true, "party_a", "X", "PartyA", "", "Y"), ended(false, "party_a", "Y", "PartyA", "replaced", "X");
			auto parseTrigger = [](const string& text) {
				JsonValue json;
				JsonReader reader;
				reader.Parse(text, json);
				return unique_ptr<Event>(Event::ParseJson(EventKind::PartyLeader, json));
			};
			unique_ptr<Event> anyLeader = parseTrigger(R"({"type": "party_leader"})");
			unique_ptr<Event> electedOnly = parseTrigger(R"({"type": "party_leader", "action": "elected", "party": "\"party_a\""})");
			unique_ptr<Event> endedOnly = parseTrigger(R"({"type": "party_leader", "action": "ended"})");
			unique_ptr<Event> otherParty = parseTrigger(R"({"type": "party_leader", "action": "elected", "party": "\"party_b\""})");
			run.Check(anyLeader->Match(&elected, context) && anyLeader->Match(&ended, context) &&
				electedOnly->Match(&elected, context) && !electedOnly->Match(&ended, context) &&
				!endedOnly->Match(&elected, context) && endedOnly->Match(&ended, context) &&
				!otherParty->Match(&elected, context), "party_leader action filters elected/ended and party, empty action matches both");
			run.Check(elected.GetType() == "party_leader" && ended.GetType() == "party_leader",
				"party_leader uses one event type for elected and ended");
			string action, partyName, reason;
			elected.GetLocalValue("action", [&](const ValueType& value) { action = ToString(value); });
			run.Check(action == "elected", "party_leader exposes $$local.action");
			ended.GetLocalValue("party_name", [&](const ValueType& value) { partyName = ToString(value); });
			ended.GetLocalValue("reason", [&](const ValueType& value) { reason = ToString(value); });
			run.Check(partyName == "PartyA" && reason == "replaced", "party_leader ended exposes $$local.party_name and $$local.reason");
			bool invalidActionRejected = false;
			try {
				parseTrigger(R"({"type": "party_leader", "action": "resigned"})");
			}
			catch (const DataException&) {
				invalidActionRejected = true;
			}
			run.Check(invalidActionRejected, "party_leader rejects an action other than elected/ended at load time");
			ChangeKind kind;
			run.Check(FindChangeKind("send_sms", kind) && kind == ChangeKind::SendSms, "send_sms is a known change kind");
		}
		{
			// 手机用的post：owner是Player::GetControlledName()
			Player& player = *world.player;
			string me, other;
			for (Citizen* citizen : world.populace->GetCitizens()) {
				if (!citizen) continue;
				if (me.empty()) me = citizen->GetName(); else { other = citizen->GetName(); break; }
			}
			const string savedName = player.GetControlledName();
			player.SetControlledName(me);
			player.GetSms().Send(other, me, "coretest sms", { "ok" }, "coretest", "story.main", *player.GetTime());
			RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
			const bool threadsOk = request.Get("sms threads") == RequestStatus::Ok;
			const JsonValue threads = request.GetResponse()["threads"];
			bool found = false;
			for (unsigned int i = 0; i < threads.size(); i++) if (threads[i]["with"].AsString() == other && threads[i]["pending"].AsBool()) found = true;
			run.Check(threadsOk && found, "sms request: threads lists the new pending conversation");
			JsonValue with(DATA_OBJECT);
			with["with"] = other;
			request.Get("sms messages", with);
			const JsonValue messages = request.GetResponse()["messages"];
			const int id = messages.size() > 0 ? messages[messages.size() - 1]["id"].AsInt() : -1;
			run.Check(id > 0 && messages[messages.size() - 1]["options"].size() == 1 && !messages[messages.size() - 1]["mine"].AsBool(),
				"sms request: messages returns the message with its options");
			run.Check(request.Get("sms unread") == RequestStatus::Ok && request.GetResponse()["count"].AsInt() >= 1, "sms request: unread counts the new message");
			JsonValue reply(DATA_OBJECT);
			reply["id"] = id; reply["option"] = 0;
			run.Check(request.Post("sms reply", reply) == RequestStatus::Ok, "sms request: reply succeeds", request.GetResponse()["error"].AsString());
			run.Check(request.Post("sms reply", reply) == RequestStatus::Conflict, "sms request: replying twice is 409");
			request.Post("sms read", with);
			request.Get("sms unread");
			run.Check(request.GetResponse()["count"].AsInt() == player.GetSms().Unread(me), "sms request: read clears the thread");
			player.GetSms().ConsumeDeliveries();

			// player段存读：短信(含发件脚本key、已回复状态)回来，再存逐字节一致
			SaveArchive archive;
			MapSaveCodec::Save(*world.map, archive);
			PlayerSaveCodec::Save(player, *world.map, archive);
			string error;
			Map* loaded = MapSaveCodec::Load(archive, error);
			Player* player2 = loaded ? PlayerSaveCodec::Load(archive, *loaded, error) : nullptr;
			run.Check(player2 != nullptr, "sms: player section loads back", error);
			if (player2) {
				const SmsMessage* back = player2->GetSms().Find(id);
				run.Check(back && back->senderScript == "story.main" && back->reply == 0 && back->options.size() == 1 && back->from == other,
					"sms: a message survives the round trip (sender script, reply, options)");
				run.Check(player2->GetSms().GetMessages().size() == player.GetSms().GetMessages().size(), "sms: every message is saved");
				const int64_t nextBefore = player.GetSms().Send("x", "y", "", {}, "", "", *player.GetTime());
				const int64_t nextAfter = player2->GetSms().Send("x", "y", "", {}, "", "", *player2->GetTime());
				run.Check(nextBefore == nextAfter, "sms: the id counter is saved");
				SaveArchive before, after;
				PlayerSaveCodec::Save(player, *world.map, before);
				PlayerSaveCodec::Save(*player2, *loaded, after);
				const SaveSection* a = before.Find(SAVE_SECTION_PLAYER);
				const SaveSection* b = after.Find(SAVE_SECTION_PLAYER);
				run.Check(a && b && a->data == b->data, "sms: the player section saves back byte for byte");
			}
			delete player2;
			delete loaded;
			player.GetSms().ConsumeDeliveries();
			player.SetControlledName(savedName);
		}
		{
			SmsApp app;
			static string failures; // TestPrintFn是函数指针，lambda不能捕获
			failures.clear();
			const bool ok = app.UnitTest([](const char* text) { failures += string(text) + "; "; });
			run.Check(ok, "sms app: wrap/first char/list time/ellipsize", failures);
		}
	}
}

namespace {
	// Canvas的抗锯齿图元(Dependence/player/canvas.md"抗锯齿图元")：多边形覆盖率、宽折线连续无缝(包括很多极短的段)、圆。
	void CheckCanvasPrimitives() {
		TestRun& run = TestRun::Get();
		Canvas canvas;
		CanvasInit(canvas, 64, 64);
		canvas.ClearScreen();
		canvas.SetColor(255, 255, 255);
		canvas.SetAlpha(1.f);
		auto red = [&](int x, int y) { return static_cast<int>(canvas.GetPixel(x, y).r); };

		const float square[8] = { 10.5f, 10.5f, 30.5f, 10.5f, 30.5f, 30.5f, 10.5f, 30.5f };
		canvas.FillPolygon(square, 4);
		run.Check(red(20, 20) == 255 && red(5, 5) == 0 && red(40, 20) == 0, "canvas FillPolygon: inside full, outside untouched");
		const int edge = red(10, 20);
		run.Check(edge > 100 && edge < 160, "canvas FillPolygon: a half-covered edge pixel is half blended", to_string(edge));

		// 很多极短的段(0.2像素一段，像贴边路被切成的小段)拼成的曲线：沿中心线每个像素都要涂满，不能有洞。
		canvas.ClearScreen();
		vector<float> curve;
		for (int i = 0; i <= 200; i++) {
			const float t = i / 200.f;
			curve.push_back(8.f + 48.f * t);
			curve.push_back(32.f + 14.f * std::sin(t * 3.14159f * 2.f));
		}
		canvas.PutPolyline(curve.data(), static_cast<int>(curve.size() / 2), 4.f);
		int holes = 0;
		// 两端是平头，端点所在的像素本来就只盖住一部分，跳过首尾几个点。
		for (size_t i = 10; i + 11 < curve.size(); i += 2) {
			if (red(static_cast<int>(curve[i]), static_cast<int>(curve[i + 1])) < 250) holes++;
		}
		run.Check(holes == 0, "canvas PutPolyline: a curve made of tiny segments has no holes along its centre", to_string(holes) + " holes");

		// 两段折线在拐角处相接(各自平头+圆头补角)：拐角外侧不缺块。
		canvas.ClearScreen();
		const float a[4] = { 10.f, 40.f, 30.f, 40.f }, b[4] = { 30.f, 40.f, 30.f, 10.f };
		canvas.PutPolyline(a, 2, 6.f);
		canvas.PutPolyline(b, 2, 6.f);
		canvas.FillCircleAA(30.f, 40.f, 3.f);
		run.Check(red(31, 41) == 255 && red(29, 39) == 255, "canvas PutPolyline + FillCircleAA: a corner between two pieces is filled");

		canvas.ClearScreen();
		canvas.FillCircleAA(32.f, 32.f, 8.f);
		run.Check(red(32, 32) == 255 && red(32, 45) == 0 && red(32, 26) == 255, "canvas FillCircleAA: centre full, outside untouched");
	}

	struct CanvasResizeCounter { int calls = 0; };
	void CountCanvasResize(void* data, int, int) { static_cast<CanvasResizeCounter*>(data)->calls++; }

	void CheckCanvasSessionReset() {
		TestRun& run = TestRun::Get();
		Canvas canvas;
		CanvasResizeCounter counter;
		CanvasInit(canvas, 64, 64);
		canvas.SetResizeFunc(&CountCanvasResize, &counter);
		CanvasResize(canvas, 80, 64);
		run.Check(counter.calls == 1, "canvas calls the registered resize handler before a session reset");
		canvas.PushKey(123);
		canvas.PushMouseButton(MOUSE_LEFT, true);
		canvas.PushMouseWheel(7);
		CanvasInit(canvas, 64, 64); // 新小游戏开始：旧回调和输入不能带过来
		CanvasResize(canvas, 80, 64);
		const MouseState mouse = canvas.GetMouseState();
		run.Check(counter.calls == 1, "canvas Init drops the old owner's resize handler");
		run.Check(!canvas.HasPendingKey() && !canvas.HasPendingMouseEvent() && canvas.ConsumeMouseWheel() == 0,
			"canvas Init drops pending keyboard/mouse/wheel input");
		run.Check(!mouse.buttons[MOUSE_LEFT] && mouse.x == 0 && mouse.y == 0, "canvas Init releases held mouse buttons and resets the cursor position");
	}

	void CheckDeductLeavesEmptyUntilCleanup() {
		TestRun& run = TestRun::Get();
		Player player;
		player.Init();
		Asset* whole = player.CreateAsset("asset_burger");
		Asset* partial = player.CreateAsset("asset_burger");
		run.Check(whole && partial, "deduct test can create hamburger assets");
		if (!whole || !partial) return;
		partial->SetCount(3);
		run.Check(player.AddByPath("right", whole), "deduct test places a whole stack in the hand");
		whole->SetCount(2);
		// 右手拿整堆，把第二堆放进一个测试用容器里走递归容器路径。
		Asset* bag = player.CreateAsset("asset_container");
		run.Check(bag != nullptr, "deduct test can create a container");
		if (bag) {
			run.Check(bag->AddContent(partial), "deduct test places a partial stack inside a container");
			run.Check(player.AddByPath("back", bag), "deduct test places that container on the back");
		}
		else {
			player.DestroyAsset(partial);
			partial = nullptr;
		}
		vector<Asset*> events;
		const bool ok = player.DeductOwned("asset_burger", 3, events);
		run.Check(ok && events.size() == 2, "DeductOwned takes a whole hand stack and one from a nested partial stack", to_string(events.size()));
		run.Check(whole->GetCount() == 0 && player.GetByPath("right") == nullptr,
			"a fully deducted stack stays allocated with count 0, but lookup treats it as absent before cleanup");
		if (partial) run.Check(partial->GetCount() == 2, "a partially deducted stack keeps its remaining count");
		const vector<Asset*> zeros = player.TakeZeroAssets();
		run.Check(zeros.size() >= 1 && player.GetByPath("right") == nullptr, "TakeZeroAssets detaches and returns the empty slot asset");
		run.Check(player.FindAssetByName(whole->GetName()) == nullptr, "zero-count asset is unregistered from its slot after cleanup");
		run.Check(player.GetByPath("right") == nullptr, "detached empty slot stays empty after cleanup");
		for (Asset* asset : zeros) player.DestroyAsset(asset);
		// zeros包含whole(槽位)和partial拆出的零数量件；原partial仍在bag里(count2)，随player析构释放。
	}

	// 导航(Core/player/player.md"导航目标"、Core/map/map.md的types请求)：类型请求去重排序、navigation start/stop/target、
	// 导航目标随player段存读、园区行人入口节点随地图存读、导航app的UnitTest。
	void CheckNavigation(TestWorld& world) {
		TestRun& run = TestRun::Get();
		Player& player = *world.player;
		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);

		auto sortedUnique = [](const JsonValue& array, vector<string>& out) {
			out.clear();
			for (auto item : array) out.push_back(item.AsString());
			vector<string> copy = out;
			sort(copy.begin(), copy.end());
			copy.erase(unique(copy.begin(), copy.end()), copy.end());
			return copy == out;
		};
		vector<string> types;
		run.Check(request.Get("building types") == RequestStatus::Ok && sortedUnique(request.GetResponse()["types"], types) && !types.empty(),
			"building types: sorted, unique, not empty", to_string(types.size()));
		std::set<string> expected;
		for (const auto& [name, building] : world.map->GetBuildings()) if (building) expected.insert(building->GetType());
		run.Check(vector<string>(expected.begin(), expected.end()) == types, "building types: exactly the types of the buildings on the map");
		run.Check(request.Get("zone types") == RequestStatus::Ok && sortedUnique(request.GetResponse()["types"], types), "zone types: sorted, unique");
		run.Check(request.Get("room types") == RequestStatus::Ok && sortedUnique(request.GetResponse()["types"], types) && !types.empty(), "room types: sorted, unique, not empty");

		// navigation start/stop/target
		const Building* building = nullptr;
		for (const auto& [name, b] : world.map->GetBuildings()) if (b && (!building || b->GetAddress() < building->GetAddress())) building = b;
		if (building) {
			const uint64_t before = player.GetNavigationTarget().generation;
			JsonValue params(DATA_OBJECT);
			params["address"] = building->GetAddress();
			run.Check(request.Post("navigation start", params) == RequestStatus::Ok && player.GetNavigationTarget().address == building->GetAddress()
				&& player.GetNavigationTarget().generation == before + 1, "navigation start: sets the target and bumps the generation");
			run.Check(request.Get("navigation target") == RequestStatus::Ok && request.GetResponse()["address"].AsString() == building->GetAddress(),
				"navigation target: returns the current target");
			JsonValue bad(DATA_OBJECT);
			bad["address"] = "no such place 1";
			run.Check(request.Post("navigation start", bad) == RequestStatus::NotFound && player.GetNavigationTarget().address == building->GetAddress(),
				"navigation start: an unknown address is 404 and keeps the target");

			// 导航目标随player段存读：地址相同、generation非0(UE据此重新规划)，再存逐字节一致。
			SaveArchive archive;
			MapSaveCodec::Save(*world.map, archive);
			PlayerSaveCodec::Save(player, *world.map, archive);
			string error;
			Map* loaded = MapSaveCodec::Load(archive, error);
			Player* player2 = loaded ? PlayerSaveCodec::Load(archive, *loaded, error) : nullptr;
			run.Check(player2 && player2->GetNavigationTarget().address == building->GetAddress() && player2->GetNavigationTarget().generation != 0,
				"navigation target: survives the player section round trip", error);
			if (player2) {
				SaveArchive again;
				PlayerSaveCodec::Save(*player2, *loaded, again);
				run.Check(again.Find(SAVE_SECTION_PLAYER)->data == archive.Find(SAVE_SECTION_PLAYER)->data, "navigation target: the player section saves back byte for byte");
			}
			// 园区行人入口节点：随地图结构段存读，节点id一致。
			if (loaded) {
				int zonesWithAccess = 0, mismatched = 0;
				for (const auto& [name, zone] : world.map->GetZones()) {
					if (!zone) continue;
					if (!zone->GetPedestrianAccessNodes().empty()) zonesWithAccess++;
					auto other = loaded->GetZones().find(name);
					if (other == loaded->GetZones().end() || !other->second) { mismatched++; continue; }
					const auto& na = zone->GetPedestrianAccessNodes();
					const auto& nb = other->second->GetPedestrianAccessNodes();
					bool same = na.size() == nb.size();
					for (size_t i = 0; same && i < na.size(); i++) same = na[i] && nb[i] && na[i]->GetId() == nb[i]->GetId();
					if (!same) mismatched++;
				}
				run.Metric("zones with pedestrian access nodes", zonesWithAccess);
				if (world.map->GetZones().empty()) run.Note("no zones in this seed's world, zone access nodes not exercised");
				else run.Check(zonesWithAccess > 0, "zones record their pedestrian access nodes");
				run.Check(mismatched == 0, "zone pedestrian access nodes survive the map round trip", to_string(mismatched) + " zones differ");
			}
			delete player2;
			delete loaded;
			run.Check(request.Post("navigation stop") == RequestStatus::Ok && player.GetNavigationTarget().address.empty(), "navigation stop: clears the target");
		}
		{
			NavigationApp app;
			static string failures; // TestPrintFn是函数指针，lambda不能捕获
			failures.clear();
			const bool ok = app.UnitTest([](const char* text) { failures += string(text) + "; "; });
			run.Check(ok, "navigation app: unit test", failures);
		}
	}

	// 全局设置字典(Core/player/settings.md)：任意键/保留类型、time_flow_ratio的校验和快捷方法、global_setting Change、
	// 两个post、player段存读逐字节一致。
	void CheckGlobalSettings(TestWorld& world) {
		TestRun& run = TestRun::Get();
		{
			GlobalSettings settings;
			run.Check(settings.GetDouble(GlobalSettings::kTimeFlowRatio, -1.0) == 1.0, "settings: time_flow_ratio defaults to 1");
			const uint64_t before = settings.ChangeCount();
			run.Check(settings.Set("coretest_int", ValueType(3)).empty() && settings.Set("coretest_text", ValueType(string("abc"))).empty() &&
				settings.Set("coretest_flag", ValueType(true)).empty(), "settings: any key accepts int/string/bool");
			run.Check(holds_alternative<int>(*settings.Find("coretest_int")) && settings.GetString("coretest_text", "") == "abc" &&
				settings.GetBool("coretest_flag", false) && settings.ChangeCount() == before + 3, "settings: values keep their type and count changes");
			settings.Set("coretest_int", ValueType(3));
			run.Check(settings.ChangeCount() == before + 3, "settings: writing the same value is not a change");
			run.Check(!settings.Set(GlobalSettings::kTimeFlowRatio, ValueType(0)).empty() && !settings.Set(GlobalSettings::kTimeFlowRatio, ValueType(string("fast"))).empty() &&
				settings.GetDouble(GlobalSettings::kTimeFlowRatio, -1.0) == 1.0, "settings: time_flow_ratio rejects zero and non-numbers and keeps the old value");
			run.Check(settings.Set(GlobalSettings::kTimeFlowRatio, ValueType(2)).empty() && holds_alternative<double>(*settings.Find(GlobalSettings::kTimeFlowRatio)) &&
				settings.GetDouble(GlobalSettings::kTimeFlowRatio, -1.0) == 2.0, "settings: time_flow_ratio given as an int is stored as a double");
			run.Check(!settings.Set("", ValueType(1)).empty() && settings.Find("missing") == nullptr && settings.GetInt("missing", 7) == 7, "settings: empty key rejected, missing key falls back");
			run.Check(settings.GetDouble(GlobalSettings::kLatitude, -1.0) == 30.0, "settings: latitude defaults to 30 (north)");
			run.Check(!settings.Set(GlobalSettings::kLatitude, ValueType(90.5)).empty() && !settings.Set(GlobalSettings::kLatitude, ValueType(string("north"))).empty() &&
				settings.Set(GlobalSettings::kLatitude, ValueType(-90)).empty() && holds_alternative<double>(*settings.Find(GlobalSettings::kLatitude)) &&
				settings.GetDouble(GlobalSettings::kLatitude, 0.0) == -90.0, "settings: latitude accepts -90..90 (stored as a double) and rejects the rest");
		}
		Player& player = *world.player;
		const double savedRatio = player.GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0);
		{
			ScriptContext context;
			GlobalSettingChange ratio("time_flow_ratio", "3 + 1");
			GlobalSettingChange custom("coretest_mode", "\"hard\"");
			GlobalSettingChange bad("time_flow_ratio", "-1");
			run.Check(player.ApplyChange(&ratio, context) && player.ApplyChange(&custom, context) && player.ApplyChange(&bad, context),
				"global_setting change: handled by Player");
			run.Check(player.GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0) == 4.0 && player.GetSettings().GetString("coretest_mode", "") == "hard",
				"global_setting change: any key, expression value, invalid time_flow_ratio ignored");
		}
		{
			RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
			JsonValue set(DATA_OBJECT);
			set["key"] = "coretest_volume"; set["value"] = 0.5;
			const bool setOk = request.Post("global setting", set) == RequestStatus::Ok;
			JsonValue get(DATA_OBJECT);
			get["key"] = "coretest_volume";
			run.Check(setOk && request.Get("global setting", get) == RequestStatus::Ok && request.GetResponse()["value"].AsDouble() == 0.5,
				"global setting requests: post then get");
			JsonValue badSet(DATA_OBJECT);
			badSet["key"] = "time_flow_ratio"; badSet["value"] = "slow";
			const bool badRejected = request.Post("global setting", badSet) == RequestStatus::BadRequest;
			get["key"] = "coretest_none";
			run.Check(badRejected && request.Get("global setting", get) == RequestStatus::NotFound, "global setting requests: invalid value is 400, missing key is 404");
		}
		{
			SaveArchive archive;
			MapSaveCodec::Save(*world.map, archive);
			PlayerSaveCodec::Save(player, *world.map, archive);
			string error;
			Map* loaded = MapSaveCodec::Load(archive, error);
			Player* player2 = loaded ? PlayerSaveCodec::Load(archive, *loaded, error) : nullptr;
			run.Check(player2 != nullptr, "settings: player section loads back", error);
			if (player2) {
				run.Check(player2->GetSettings().GetAll() == player.GetSettings().GetAll() && player2->GetSettings().GetDouble(GlobalSettings::kTimeFlowRatio, 1.0) == 4.0,
					"settings: every global setting survives the round trip with its type");
				SaveArchive again;
				PlayerSaveCodec::Save(*player2, *loaded, again);
				const SaveSection* a = archive.Find(SAVE_SECTION_PLAYER);
				const SaveSection* b = again.Find(SAVE_SECTION_PLAYER);
				run.Check(a && b && a->data == b->data, "settings: the player section saves back byte for byte");
			}
			delete player2;
			delete loaded;
		}
		player.GetSettings().Set(GlobalSettings::kTimeFlowRatio, ValueType(savedRatio));
	}
}

namespace {
	// remove_value / deactivate_milestone / player_sleep事件 / remove_npc(removed状态) / teleport_player(只测解析)。
	void CheckScriptChangesAndRemoval(TestWorld& world, const TestOptions& options) {
		TestRun& run = TestRun::Get();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);
		const filesystem::path path = dir / "coretest_changes.script";
		{
			ofstream out(path, ios::binary);
			out << R"({ "milestones": [
	{ "milestone": "start", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [
		{ "type": "set_value", "variable": "self.user.coretest_a", "value": "1" },
		{ "type": "set_value", "variable": "self.user.coretest_a.x", "value": "1" },
		{ "type": "set_value", "variable": "self.user.coretest_a[0].y", "value": "1" },
		{ "type": "set_value", "variable": "self.user.coretest_a_keep", "value": "1" },
		{ "type": "set_value", "variable": "self.user.coretest_b", "value": "1" },
		{ "type": "set_value", "variable": "self.user.coretest_b.x", "value": "1" },
		{ "type": "set_value", "variable": "coretest_global", "value": "2" },
		{ "type": "remove_value", "variable": "self.user.coretest_a", "recursive": true },
		{ "type": "remove_value", "variable": "self.user.coretest_b" },
		{ "type": "remove_value", "variable": "coretest_global" },
		{ "type": "deactivate_milestone", "milestone": "sleep" }
	  ], "dialogs": [], "subsequences": [] },
	{ "milestone": "sleep", "triggers": [ { "type": "player_sleep", "name": "\"coretest_sleeper\"" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [ { "type": "set_value", "variable": "self.user.slept", "value": "$$local.hour" } ], "dialogs": [], "subsequences": [] },
	{ "milestone": "parse", "triggers": [ { "type": "player_revive" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [ { "type": "teleport_player", "destination": "\"nowhere\"" }, { "type": "remove_npc", "name": "\"nobody\"" } ],
	  "dialogs": [], "subsequences": [] }
] })";
		}
		ScriptContext context;
		context.system = world.story->GetSystemScript();
		context.global = world.story->GetGlobalScript();
		auto apply = [&](Script& script, Event& event) {
			ScriptContext local = context;
			local.local = &event;
			const vector<ScriptAction> actions = script.MatchEvent(&event, local, nullptr);
			local.self = &script;
			int changes = 0;
			for (const ScriptAction& action : actions) {
				if (const Change* const* change = get_if<const Change*>(&action)) {
					world.story->ApplyChange(*change, local);
					changes++;
				}
			}
			return changes;
		};

		Script script(&Registry::Get().GetScriptFactory(), "");
		script.ReadMilestones(path.string());
		PlayerSleepEvent otherSleeper("someone_else", 8.0, "2100-01-01 08:00:00");
		run.Check(apply(script, otherSleeper) == 0, "player_sleep: the name filter skips other sleepers");
		PlayerSleepEvent sleep("coretest_sleeper", 7.5, "2100-01-01 08:00:00");
		const int sleptChanges = apply(script, sleep);
		const ValueType* slept = script.FindValue("user.slept");
		run.Check(sleptChanges == 1 && slept && ToString(*slept) == "7.5", "player_sleep: parsed, matched by name, $$local.hour readable",
			slept ? ToString(*slept) : string("missing"));
		PlayerReviveEvent revive("x");
		ScriptContext reviveContext = context;
		reviveContext.local = &revive;
		const vector<ScriptAction> parsed = script.MatchEvent(&revive, reviveContext, nullptr);
		run.Check(parsed.size() == 2 && get_if<const Change*>(&parsed[0]) && ChangeCast<TeleportPlayerChange>(*get_if<const Change*>(&parsed[0])) &&
			get_if<const Change*>(&parsed[1]) && ChangeCast<RemoveNpcChange>(*get_if<const Change*>(&parsed[1])),
			"teleport_player and remove_npc parse from JSON");

		GameStartEvent start;
		apply(script, start);
		run.Check(script.FindValue("user.coretest_a") == nullptr && world.story->GetGlobalScript()->FindValue("coretest_global") == nullptr,
			"remove_value: self. and global variables are gone after set_value + remove_value");
		run.Check(script.FindValue("user.coretest_a.x") == nullptr && script.FindValue("user.coretest_a[0].y") == nullptr && script.FindValue("user.coretest_a_keep") != nullptr,
			"remove_value recursive: variables under it (.x, [0].y) go too, a same-prefix variable stays");
		run.Check(script.FindValue("user.coretest_b") == nullptr && script.FindValue("user.coretest_b.x") != nullptr,
			"remove_value without recursive: only the variable itself goes");
		run.Check(apply(script, sleep) == 0, "deactivate_milestone: the deactivated milestone no longer triggers");

		// self的写入限制：脚本只能写self.user.xxx，程序维护的self.name等改不了也删不掉；五类会写变量的Change共用FindWritableVariable。
		script.SetValue("name", ValueType(string("original")));
		ScriptContext writeContext = context;
		writeContext.self = &script;
		for (const char* name : { "self.name", "self.user", "self.user.", "self.username", "system.x", "local.x" }) {
			string key;
			run.Check(FindWritableVariable(name, writeContext, key, "coretest") == nullptr, string("variable write rule: ") + name + " is refused");
		}
		string key;
		run.Check(FindWritableVariable("self.user.a.b", writeContext, key, "coretest") == &script && key == "user.a.b", "variable write rule: self.user.xxx is the script's own variable");
		run.Check(FindWritableVariable("coretest_x", writeContext, key, "coretest") == context.global && key == "coretest_x", "variable write rule: no prefix is a global variable");
		SetValueChange rename("self.name", "'changed'");
		RemoveValueChange removeName("self.name");
		world.story->ApplyChange(&rename, writeContext);
		world.story->ApplyChange(&removeName, writeContext);
		run.Check(script.FindValue("name") && ToString(*script.FindValue("name")) == "original", "set_value/remove_value leave self.name untouched");

		// remove_npc：挑一个在场、有工作的非党员市民(党员被移除会触发党首通知，和这里无关)。
		Citizen* target = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen && citizen->IsActive() && citizen->GetJob()) { target = citizen; break; }
		}
		if (!target) return;
		const string targetName = target->GetName();
		Script owned(&Registry::Get().GetScriptFactory(), "");
		owned.ReadMilestones(path.string());
		owned.SetOwner(ScriptOwnerKind::Citizen, target);
		PlayerSleepEvent ownedSleep("coretest_sleeper", 1.0, "");
		const bool respondedBefore = apply(owned, ownedSleep) == 1;

		vector<Room*> rooms;
		for (const auto& [name, building] : world.map->GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) rooms.push_back(room);
		}
		Job* job = target->GetJob();
		Emigration::Remove(*world.society, rooms, target, world.map, world.traffic);
		if (world.traffic) world.traffic->FlushPendingVehicleRemovals();
		bool ownsRoom = false;
		for (Room* room : rooms) if (room && room->GetOwner() == target) ownsRoom = true;
		bool ownsOtherEstate = false;
		for (const auto& [name, building] : world.map->GetBuildings()) if (building && building->GetOwner() == target) ownsOtherEstate = true;
		for (const auto& [name, zone] : world.map->GetZones()) if (zone && zone->GetOwner() == target) ownsOtherEstate = true;
		bool ownsEstateOrVehicleAsset = false;
		for (Asset* asset : target->GetAssets()) {
			ownsEstateOrVehicleAsset |= dynamic_cast<EstateAsset*>(asset) != nullptr || dynamic_cast<VehicleAsset*>(asset) != nullptr;
		}
		run.Check(target->IsRemoved() && !target->IsActive() && !target->IsDead() && !target->IsDeparted(), "remove_npc: removed is its own state, not dead or departed");
		run.Check(target->GetJob() == nullptr && job->GetOccupant() != target && !ownsRoom && !ownsOtherEstate && !ownsEstateOrVehicleAsset &&
			world.society->GetLedger().Balance(Holder::Of(target)) == 0, "remove_npc: settled like emigration (job freed, rooms given up, balance zero)");
		run.Check(respondedBefore && apply(owned, ownedSleep) == 0, "a removed citizen's scripts no longer respond to events");

		// 被打死留下尸体的人：尸体标记、位置和朝向也要原样回来(UE层靠它在读档后把尸体重新摆出来)。
		Citizen* body = nullptr;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen && citizen->IsActive() && citizen != target) { body = citizen; break; }
		}
		const string bodyName = body ? body->GetName() : string();
		if (body) {
			body->TakeDamage(body->GetMaxHealth() + 1.f);
			Demography::SettleKilled(*world.map, *world.society, body);
			body->LeaveCorpse(12.5f, 34.25f, 1.5f, 77.f);
		}

		SaveArchive archive;
		MapSaveCodec::Save(*world.map, archive);
		PopulaceSaveCodec::Save(*world.populace, *world.map, nullptr, archive);
		string error;
		Map* map2 = MapSaveCodec::Load(archive, error);
		vector<pair<JobExperience*, int>> pending;
		Populace* populace2 = map2 ? PopulaceSaveCodec::Load(archive, *map2, pending, error) : nullptr;
		Citizen* loaded = populace2 ? populace2->FindCitizenByName(targetName) : nullptr;
		run.Check(loaded && loaded->IsRemoved() && !loaded->IsActive(), "remove_npc: the removed state survives a save round trip", error);
		if (body) {
			Citizen* loadedBody = populace2 ? populace2->FindCitizenByName(bodyName) : nullptr;
			float x = 0.f, y = 0.f, z = 0.f;
			if (loadedBody) loadedBody->GetPosition(x, y, z);
			run.Check(loadedBody && loadedBody->IsDead() && loadedBody->HasCorpse() && loadedBody->HasPosition() && x == 12.5f && y == 34.25f && z == 1.5f &&
				loadedBody->GetCorpseYaw() == 77.f, "a corpse (flag, position and facing) survives a save round trip", error);
		}
		delete populace2;
		delete map2;
	}

	// 固定返回一份响应、记下收到的请求的RequestHandle，测展平和清旧结果用。
	class RecordingRequest : public RequestHandle {
	public:
		using RequestHandle::Get;
		using RequestHandle::Post;
		RequestStatus Get(const char* type, const JsonValue& params) override { return Record(false, type, params); }
		RequestStatus Post(const char* type, const JsonValue& params) override { return Record(true, type, params); }
		const JsonValue& GetResponse() const override { return response; }

		RequestStatus status = RequestStatus::Ok;
		JsonValue response;
		bool lastPost = false;
		string lastType;
		JsonValue lastParams;

	private:
		RequestStatus Record(bool post, const char* type, const JsonValue& params) {
			lastPost = post;
			lastType = type;
			lastParams = params;
			return status;
		}
	};

	JsonValue ParseJson(const string& text) {
		JsonValue value;
		JsonReader reader;
		reader.Parse(text, value);
		return value;
	}

	void CheckSubsequenceActivationOnce(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);
		auto writeScript = [&](const string& fileName, const char* drop) {
			const filesystem::path path = dir / fileName;
			ofstream out(path, ios::binary);
			out << R"({ "milestones": [
	{ "milestone": "push", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [], "dialogs": [], "subsequences": [ "follow" ] },
	{ "milestone": "follow", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": ")" << drop << R"(", "description": "", "goal": "",
	  "changes": [ { "type": "set_value", "variable": "self.user.followed", "value": "1" } ], "dialogs": [], "subsequences": [] }
] })";
			return path;
		};
		auto fire = [](Script& script, GameStartEvent& event) {
			ScriptContext context;
			context.self = &script;
			const vector<ScriptAction> actions = script.MatchEvent(&event, context, nullptr);
			int count = 0;
			for (const ScriptAction& action : actions) {
				if (get_if<const Change*>(&action)) count++;
			}
			return count;
		};

		// 后续里程碑可重复触发：父里程碑再触发不能把还在actives里的同一个节点再插一遍。
		{
			const filesystem::path path = writeScript("coretest_subsequence_repeat.script", "false");
			Script script(nullptr, "");
			script.ReadMilestones(path.string());
			GameStartEvent event;
			const int first = fire(script, event), second = fire(script, event), third = fire(script, event);
			run.Check(first == 0 && second == 1 && third == 1,
				"a repeatable parent does not insert an already-active repeatable subsequence twice", to_string(second) + "," + to_string(third));
			script.DeactivateMilestone("follow");
			const int afterDeactivate = fire(script, event), reactivated = fire(script, event);
			run.Check(afterDeactivate == 0 && reactivated == 1,
				"a deactivated milestone can still be reactivated by a later subsequence activation", to_string(afterDeactivate) + "," + to_string(reactivated));
		}

		// 后续里程碑drop后算永久完成：父里程碑再触发不再把它重新加回actives。
		{
			const filesystem::path path = writeScript("coretest_subsequence_drop.script", "true");
			Script script(nullptr, "");
			script.ReadMilestones(path.string());
			GameStartEvent event;
			const int first = fire(script, event), second = fire(script, event);
			const int third = fire(script, event), fourth = fire(script, event);
			run.Check(first == 0 && second == 1 && third == 0 && fourth == 0,
				"a dropped subsequence stays finished after its repeatable parent fires again",
				to_string(first) + "," + to_string(second) + "," + to_string(third) + "," + to_string(fourth));
		}
	}


	// 载入.script中途抛异常时，已经new出的Milestone/Event/Change/Dialog(含分支选项的嵌套内容)都要释放(Core/story/script.md)。
	// 泄漏看不见，只能反复载入同一份写错的脚本，看进程私有内存涨不涨：每次漏掉的是整个第一个里程碑+半个对话。
	void CheckScriptLoadFailureCleanup(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);

		string changes;
		for (int i = 0; i < 40; ++i) {
			if (i > 0) changes += ", ";
			changes += R"({ "type": "set_value", "variable": "self.user.coretest_load_failure_long_name_)" + to_string(i) +
				R"(", "value": "'a string value long enough to live on the heap'" })";
		}
		const string goodMilestone = R"({ "milestone": "first", "triggers": [ { "type": "game_start" }, { "type": "time_up", "name": "coretest_timer_name_long" } ],
  "visible": false, "drop": "false", "description": "", "goal": "", "changes": [ )" + changes + R"( ],
  "dialogs": [ { "condition": "true", "list": [ { "speaker": "coretest speaker name", "content": "coretest dialog content long enough" },
    [ { "condition": "true", "option": "coretest option one", "changes": [ )" + changes + R"( ], "dialogs": [] } ] ] } ],
  "subsequences": [] })";
		// 第二个里程碑：分支段第一个选项已经建好(嵌套Change+嵌套对话)，第二个选项的嵌套Change写错了请求类型。
		const string badMilestone = R"({ "milestone": "second", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false",
  "description": "", "goal": "", "changes": [ )" + changes + R"( ],
  "dialogs": [ { "condition": "true", "list": [ { "speaker": "coretest speaker name", "content": "coretest dialog content long enough" },
    [ { "condition": "true", "option": "coretest option one", "changes": [ )" + changes + R"( ],
        "dialogs": [ { "condition": "true", "list": [ { "speaker": "coretest nested speaker", "content": "coretest nested content long" } ] } ] },
      { "condition": "true", "option": "coretest option two", "changes": [ )" + changes +
			R"(, { "type": "request_get", "request": "no such", "variable": "self.user.x" } ], "dialogs": [] } ] ] } ],
  "subsequences": [] })";
		const filesystem::path path = dir / "coretest_load_failure.script";
		{
			ofstream out(path, ios::binary);
			out << R"({ "milestones": [ )" << goodMilestone << ", " << badMilestone << " ] }";
		}

		auto loadOnce = [&]() {
			try {
				Script script(&Registry::Get().GetScriptFactory(), "");
				script.ReadMilestones(path.string());
			}
			catch (const DataException&) {
				return true;
			}
			return false;
		};
		run.Check(loadOnce(), "script load: an error inside a nested option's changes fails at load time");
		for (int i = 0; i < 50; ++i) loadOnce(); // 先让堆长到稳定大小
		const double before = ReadProcessMemory().privateMB;
		constexpr int kLoads = 2000;
		bool allFailed = true;
		for (int i = 0; i < kLoads; ++i) allFailed = loadOnce() && allFailed;
		const double growth = ReadProcessMemory().privateMB - before;
		run.Check(allFailed, "script load: a failed load is not cached (every retry fails again)");
		run.Metric("script load failure memory growth", growth, "MB");
		// 修之前每次漏约百余个本体(几十KB)，2000次是几十MB；不漏时只有堆碎片的抖动。
		run.Check(growth < 4.0, "script load: repeated failed loads do not leak", to_string(growth) + " MB after " + to_string(kLoads) + " loads");

		// 同名里程碑只保留第一个，后面的本体直接释放，载入照常成功。
		const filesystem::path duplicatePath = dir / "coretest_duplicate_milestone.script";
		{
			ofstream out(duplicatePath, ios::binary);
			out << R"({ "milestones": [ )" << goodMilestone << ", " << goodMilestone << " ] }";
		}
		bool duplicateLoaded = true;
		try {
			Script script(&Registry::Get().GetScriptFactory(), "");
			script.ReadMilestones(duplicatePath.string());
		}
		catch (const DataException&) {
			duplicateLoaded = false;
		}
		run.Check(duplicateLoaded, "script load: a duplicate milestone name is ignored, not an error");
	}

	// 一个Script合并多个文件时的跨文件重名里程碑(Core/story/script.md)：后读的覆盖先读的，打Warning，同一组文件只警告一次。
	int duplicateMilestoneWarnings = 0;
	void CountDuplicateMilestoneWarning(DebugLevel level, const char* text) {
		if (level == DebugLevel::Warning && text && strstr(text, "Duplicate milestone 'coretest_shared'")) duplicateMilestoneWarnings++;
	}

	void CheckCrossFileDuplicateMilestones(TestWorld& world, const TestOptions& options) {
		TestRun& run = TestRun::Get();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);
		auto writeFile = [&](const string& file, const string& value, const string& own) {
			const filesystem::path path = dir / file;
			ofstream out(path, ios::binary);
			out << R"({ "milestones": [
	{ "milestone": "coretest_shared", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [ { "type": "set_value", "variable": "self.user.coretest_shared", "value": ")" << value << R"(" } ], "dialogs": [], "subsequences": [] },
	{ "milestone": ")" << own << R"(", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false", "description": "", "goal": "",
	  "changes": [ { "type": "set_value", "variable": "self.user.)" << own << R"(", "value": "1" } ], "dialogs": [], "subsequences": [] }
] })";
			return path.string();
		};
		const string first = writeFile("coretest_duplicate_first.script", "1", "coretest_only_first");
		const string second = writeFile("coretest_duplicate_second.script", "2", "coretest_only_second");

		const DebugSink previousSink = GetDebugSink();
		SetDebugSink(&CountDuplicateMilestoneWarning);
		duplicateMilestoneWarnings = 0;
		{
			Script script(&Registry::Get().GetScriptFactory(), "");
			script.ReadMilestones(first);
			script.ReadMilestones(second);
			script.ReadMilestones(second); // 同一个文件再读一遍不算重名

			ScriptContext context;
			context.system = world.story->GetSystemScript();
			context.global = world.story->GetGlobalScript();
			GameStartEvent start;
			context.local = &start;
			const vector<ScriptAction> actions = script.MatchEvent(&start, context, nullptr);
			context.self = &script;
			for (const ScriptAction& action : actions) {
				if (const Change* const* change = get_if<const Change*>(&action)) world.story->ApplyChange(*change, context);
			}
			const ValueType* shared = script.FindValue("user.coretest_shared");
			run.Check(shared && ToString(*shared) == "2", "duplicate milestone across files: the later file wins",
				shared ? ToString(*shared) : string("missing"));
			run.Check(actions.size() == 3 && script.FindValue("user.coretest_only_first") && script.FindValue("user.coretest_only_second"),
				"duplicate milestone across files: the other milestones of both files still run", to_string(actions.size()) + " actions");
		}
		for (int i = 0; i < 20; ++i) { // 很多市民各自读同一组文件
			Script script(&Registry::Get().GetScriptFactory(), "");
			script.ReadMilestones(first);
			script.ReadMilestones(second);
		}
		SetDebugSink(previousSink);
		run.Check(duplicateMilestoneWarnings == 1, "duplicate milestone across files: warned once per file pair, not once per Script",
			to_string(duplicateMilestoneWarnings) + " warnings");
	}

	// request_get / request_post(Dependence/story/change.md)：载入时校验请求类型和方法，params求值，结果展平进接收变量。
	void CheckScriptRequests(TestWorld& world, const TestOptions& options) {
		TestRun& run = TestRun::Get();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);
		auto writeScript = [&](const string& file, const string& changes) {
			const filesystem::path path = dir / file;
			ofstream out(path, ios::binary);
			out << R"({ "milestones": [ { "milestone": "start", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false",
  "description": "", "goal": "", "changes": [ )" << changes << R"( ], "dialogs": [], "subsequences": [] } ] })";
			return path.string();
		};

		// 载入时校验：不存在的类型、方法用错、params不是对象都直接抛DataException。
		auto loadFails = [&](const string& file, const string& changes) {
			const string path = writeScript(file, changes);
			try {
				Script script(&Registry::Get().GetScriptFactory(), "");
				script.ReadMilestones(path);
			}
			catch (const DataException&) {
				return true;
			}
			return false;
		};
		run.Check(loadFails("coretest_request_unknown.script", R"({ "type": "request_get", "request": "no such", "variable": "self.user.x" })"),
			"request_get: an unknown request type fails at load time");
		run.Check(loadFails("coretest_request_method.script", R"({ "type": "request_get", "request": "sms read", "variable": "self.user.x" })"),
			"request_get: a Post-only request type fails at load time");
		run.Check(loadFails("coretest_request_params.script", R"({ "type": "request_get", "request": "game time", "params": "x" })"),
			"request_get: params that is not an object fails at load time");

		// 真实请求：同一个里程碑里后面的change能读到前面请求写进去的结果(执行时才求值)。
		const string path = writeScript("coretest_request.script", R"(
	{ "type": "request_get", "request": "random citizen", "variable": "self.user.r" },
	{ "type": "request_get", "request": "citizen home", "params": { "name": "$$self.user.r.name" }, "variable": "self.user.home" },
	{ "type": "request_get", "request": "citizen home", "params": { "name": "'no such person'" }, "variable": "self.user.missing" },
	{ "type": "request_get", "request": "game time", "variable": "coretest_time" },
	{ "type": "request_get", "request": "game time", "variable": "system.coretest_time" },
	{ "type": "request_get", "request": "game time" },
	{ "type": "request_get", "request": "global setting", "params": { "key": "'time_flow_ratio'" }, "variable": "self.user.g0" },
	{ "type": "request_post", "request": "global setting", "params": { "key": "'time_flow_ratio'", "value": "$$self.user.g0.value" }, "variable": "self.user.p" },
	{ "type": "request_get", "request": "global setting", "params": { "key": "'time_flow_ratio'" }, "variable": "self.user.g1" })");
		Script script(&Registry::Get().GetScriptFactory(), "");
		script.ReadMilestones(path);
		ScriptContext context;
		context.system = world.story->GetSystemScript();
		context.global = world.story->GetGlobalScript();
		GameStartEvent start;
		context.local = &start;
		const vector<ScriptAction> actions = script.MatchEvent(&start, context, nullptr);
		context.self = &script;
		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
		int requests = 0;
		for (const ScriptAction& action : actions) {
			const Change* const* change = get_if<const Change*>(&action);
			if (!change || !*change) continue;
			if ((*change)->GetKind() == ChangeKind::RequestGet) {
				Story::ApplyGetRequest(*static_cast<const RequestGetChange*>(*change), context, request);
				requests++;
			}
			else if ((*change)->GetKind() == ChangeKind::RequestPost) {
				Story::ApplyPostRequest(*static_cast<const RequestPostChange*>(*change), context, request);
				requests++;
			}
		}
		run.Check(requests == 9, "request_get/request_post parse from JSON", to_string(requests));
		auto value = [&](Container* container, const string& name) {
			const ValueType* found = container ? container->FindValue(name) : nullptr;
			return found ? ToString(*found) : string("<missing>");
		};
		const string picked = value(&script, "user.r.name");
		const Citizen* citizen = world.populace->FindCitizenByName(picked);
		run.Check(value(&script, "user.r") == "200" && citizen && citizen->IsActive() && citizen->GetRoom(),
			"request_get random citizen: status 200 and an active citizen with a home", picked);
		run.Check(value(&script, "user.home") == "200" && !value(&script, "user.home.address").empty() && value(&script, "user.home.address") != "<missing>",
			"request_get citizen home: params evaluated from the previous request's result", value(&script, "user.home.address"));
		run.Check(value(&script, "user.missing") == "404" && value(&script, "user.missing.error") != "<missing>",
			"request_get: a failed request writes its status and the error text", value(&script, "user.missing.error"));
		run.Check(value(context.global, "coretest_time") == "200" && value(context.global, "coretest_time.date") != "<missing>",
			"request_get: a receiver without prefix is a global variable");
		run.Check(context.system->FindValue("coretest_time") == nullptr && context.system->FindValue("coretest_time.date") == nullptr,
			"request_get: a system. receiver is not written");
		run.Check(value(&script, "user.p") == "200" && value(&script, "user.g1.value") == value(&script, "user.g0.value") && value(&script, "user.g0") == "200",
			"request_post global setting: written and read back through script variables", value(&script, "user.g0.value"));
		context.global->RemoveValue("coretest_time", true);

		// 展平规则和清旧结果：固定响应，检查对象/数组/嵌套数组/长度/null，以及params的求值。
		Script flat(&Registry::Get().GetScriptFactory(), "");
		ScriptContext flatContext;
		flatContext.self = &flat;
		flat.SetValue("k", ValueType(string("bgm")));
		flat.SetValue("user.s.old", ValueType(1));
		flat.SetValue("user.s.list[5].x", ValueType(1));
		flat.SetValue("user.s_other", ValueType(1));
		RecordingRequest recording;
		recording.response = ParseJson(R"({"a": 1, "list": [{"x": "p"}, {"x": "q"}], "nested": [[1, 2]], "n": null, "f": 1.5, "b": true})");
		RequestPostChange post("music track", R"({"track": "$$self.k", "n": 3, "arr": ["'a'", 2], "obj": {"z": "1 + 1"}})", "self.user.s");
		Story::ApplyPostRequest(post, flatContext, recording);
		run.Check(recording.lastPost && recording.lastType == "music track" && recording.lastParams["track"].AsString() == "bgm" &&
			recording.lastParams["n"].AsInt() == 3 && recording.lastParams["arr"][0u].AsString() == "a" && recording.lastParams["arr"][1u].AsInt() == 2 &&
			recording.lastParams["obj"]["z"].AsInt() == 2, "request_post: string leaves of params are evaluated, numbers kept", recording.lastParams.WriteCompact());
		run.Check(value(&flat, "user.s") == "200" && value(&flat, "user.s.a") == "1" && value(&flat, "user.s.list") == "2" && value(&flat, "user.s.list[1].x") == "q" &&
			value(&flat, "user.s.nested") == "1" && value(&flat, "user.s.nested[0]") == "2" && value(&flat, "user.s.nested[0][1]") == "2" &&
			value(&flat, "user.s.f") == "1.5" && flat.FindValue("user.s.b") && ToBool(*flat.FindValue("user.s.b")) && flat.FindValue("user.s.n") == nullptr,
			"request: the response is flattened under the receiver, arrays store their length");
		run.Check(flat.FindValue("user.s.old") == nullptr && flat.FindValue("user.s.list[5].x") == nullptr && value(&flat, "user.s_other") == "1",
			"request: the previous result is cleared first, a same-prefix variable is kept");
		recording.status = RequestStatus::Conflict;
		recording.response = ParseJson(R"({"error": "busy"})");
		RequestGetChange get("music track", "", "self.user.s");
		Story::ApplyGetRequest(get, flatContext, recording);
		run.Check(!recording.lastPost && value(&flat, "user.s") == "409" && value(&flat, "user.s.error") == "busy" && flat.FindValue("user.s.a") == nullptr,
			"request: a failure replaces the old result with the status and error");

		// puzzle_result用同一个展平函数，数组名本身也是长度。
		PuzzleResultEvent puzzle;
		puzzle.SetFromJson(ParseJson(R"({"profit": [3, -3], "completed": true})"));
		const auto& fields = puzzle.GetFields();
		run.Check(fields.count("profit") && ToString(fields.at("profit")) == "2" && fields.count("profit[1]") && ToString(fields.at("profit[1]")) == "-3",
			"puzzle_result: arrays flatten with their length");
	}

	// transfer_money和account balance(Core/society/economy.md"脚本转账和余额")：载入检查、四种账户、先现金后存款再记负、写错了什么都不改。
	void CheckTransferMoney(TestWorld& world, const TestOptions& options) {
		TestRun& run = TestRun::Get();
		Society& society = *world.society;
		Ledger& ledger = society.GetLedger();
		error_code ec;
		const filesystem::path dir = filesystem::absolute(filesystem::path(options.outDir) / "save");
		filesystem::create_directories(dir, ec);
		int scripts = 0; // 解析结果按路径缓存，每段脚本要用不同的文件名
		auto loads = [&](const string& change) {
			const filesystem::path path = dir / ("coretest_transfer" + to_string(scripts++) + ".script");
			{
				ofstream out(path, ios::binary);
				out << R"({ "milestones": [ { "milestone": "start", "triggers": [ { "type": "game_start" } ], "visible": false, "drop": "false",
  "description": "", "goal": "", "changes": [ )" << change << R"( ], "dialogs": [], "subsequences": [] } ] })";
			}
			try {
				Script script(&Registry::Get().GetScriptFactory(), "");
				script.ReadMilestones(path.string());
			}
			catch (const DataException&) {
				return false;
			}
			return true;
		};
		run.Check(loads(R"({ "type": "transfer_money", "from": "outside", "to": "citizen", "amount": "100" })"), "transfer_money: a valid change loads");
		run.Check(!loads(R"({ "type": "transfer_money", "from": "bank", "to": "citizen", "amount": "100" })"), "transfer_money: an unknown account kind fails at load time");
		run.Check(!loads(R"({ "type": "transfer_money", "from": "outside", "to": "citizen" })"), "transfer_money: a missing amount fails at load time");

		// 两个在场的市民，和一个占着房间的组织。
		vector<Citizen*> people;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (citizen && citizen->IsActive() && people.size() < 2) people.push_back(citizen);
		}
		Organization* organization = nullptr;
		Room* office = nullptr;
		for (Organization* candidate : society.GetOrganizations()) {
			for (Component* component : candidate->GetComponents()) {
				if (!office && component && !component->GetRooms().empty()) {
					organization = candidate;
					office = component->GetRooms().front();
				}
			}
		}
		if (people.size() < 2 || !office) {
			run.Check(false, "transfer_money: the test world has two citizens and an organization with a room");
			return;
		}
		const Holder payer = Holder::Of(people[0]);
		const Holder other = Holder::Of(people[1]);
		const Holder company = Holder::Of(organization);
		const string previousPlayer = world.player->GetControlledName();
		world.player->SetControlledName(people[0]->GetName());

		ScriptContext context;
		context.system = world.story->GetSystemScript();
		context.global = world.story->GetGlobalScript();
		auto quote = [](const string& text) { return "\"" + text + "\""; };
		auto transfer = [&](const string& from, const string& fromName, const string& to, const string& toName, const string& amount) {
			return Economy::ApplyTransferMoney(society, world.map, world.populace, world.player,
				TransferMoneyChange(from, fromName, to, toName, amount), context);
		};

		// 清成已知的起点：现金1000元、存款500元。
		Emigration::Liquidate(society, people[0]);
		ledger.Transfer(payer, Holder::Outside(), ledger.Balance(payer), Flow::INJECTION);
		ledger.Transfer(Holder::Outside(), payer, -ledger.Balance(payer), Flow::INJECTION);
		ledger.Transfer(Holder::Outside(), payer, 150000, Flow::INJECTION);
		society.GetTreasury().Deposit(ledger, people[0], 50000);

		int64_t before = ledger.Balance(other);
		run.Check(transfer("citizen", "", "citizen", quote(people[1]->GetName()), "30000") && ledger.Balance(payer) == 70000 &&
			society.GetTreasury().DepositOf(people[0]) == 50000 && ledger.Balance(other) == before + 30000,
			"transfer_money: an empty citizen name is the player, cash is spent before the deposit");
		before = ledger.Balance(company);
		run.Check(transfer("citizen", quote(people[0]->GetName()), "organization", quote(office->GetAddress()), "100000") && ledger.Balance(payer) == 0 &&
			society.GetTreasury().DepositOf(people[0]) == 20000 && ledger.Balance(company) == before + 100000,
			"transfer_money: an organization is found by a room address, the deposit covers what cash cannot");
		run.Check(transfer("citizen", "", "government", "", "50000") && ledger.Balance(payer) == -30000 && society.GetTreasury().DepositOf(people[0]) == 0,
			"transfer_money: the balance goes negative once cash and deposit are used up", to_string(ledger.Balance(payer)));
		before = ledger.Balance(company);
		run.Check(transfer("organization", quote(organization->GetMod()->GetName()), "citizen", "", "30000") && ledger.Balance(payer) == 0 &&
			ledger.Balance(company) == before - 30000, "transfer_money: an organization is found by its name");
		run.Check(transfer("outside", "", "citizen", "", "3000000 * 1000.0") && ledger.Balance(payer) == 3000000000LL,
			"transfer_money: an amount beyond 32 bits is transferred exactly", to_string(ledger.Balance(payer)));

		// 查询：四项和合计；超过32位的数写进脚本变量不能被截断。
		Script holder(&Registry::Get().GetScriptFactory(), "");
		context.self = &holder;
		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
		auto query = [&](const string& params) {
			Story::ApplyGetRequest(RequestGetChange("account balance", params, "self.user.b"), context, request);
			const ValueType* status = holder.FindValue("user.b");
			return status ? ToInt(*status) : 0;
		};
		auto field = [&](const string& name) {
			const ValueType* value = holder.FindValue("user.b." + name);
			return value ? ToDouble(*value) : -1.0;
		};
		society.GetTreasury().Deposit(ledger, people[0], 1000000);
		organization->AdjustShares(people[0], 1);
		const Society::Account account = society.AccountOf(payer);
		const int citizenStatus = query(R"({"kind": "'citizen'"})");
		run.Check(citizenStatus == 200 && field("cash") == 2999000000.0 && field("deposit") == 1000000.0 &&
			field("stock") == static_cast<double>(account.stock) && field("bond") == 0.0 && field("total") == static_cast<double>(account.Total()) &&
			account.stock == society.GetMarket().Price(ledger, organization),
			"account balance: a citizen's cash, deposit, bonds, stocks and total, beyond 32 bits",
			to_string(citizenStatus) + " cash " + to_string(field("cash")) + " stock " + to_string(field("stock")) + " total " + to_string(field("total")));
		organization->AdjustShares(people[0], -1);
		run.Check(query(R"({"kind": "'government'"})") == 200 && field("total") == static_cast<double>(society.GetTreasury().NetPosition(ledger)),
			"account balance: the government's total is its net position");
		run.Check(query("{\"kind\": \"'organization'\", \"name\": \"'" + office->GetAddress() + "'\"}") == 200 &&
			field("cash") == static_cast<double>(ledger.Balance(company)), "account balance: an organization by room address");
		run.Check(query(R"({"kind": "'citizen'", "name": "'no such person'"})") == 404 && query(R"({"kind": "'bank'"})") == 400 &&
			query(R"({"kind": "'organization'"})") == 400, "account balance: unknown citizen 404, unknown kind or missing organization name 400");

		// 写错了：什么都不改。
		const int64_t outsideBefore = ledger.Balance(Holder::Outside());
		const int64_t payerBefore = ledger.Balance(payer);
		run.Check(!transfer("citizen", quote("no such person"), "government", "", "100") && !transfer("citizen", "", "citizen", "", "100") &&
			!transfer("citizen", "", "outside", "", "-100") && !transfer("citizen", "", "outside", "", "0") && !transfer("citizen", "", "outside", "", quote("abc")) &&
			ledger.Balance(Holder::Outside()) == outsideBefore && ledger.Balance(payer) == payerBefore,
			"transfer_money: an unknown name, the same account twice or a non-positive amount changes nothing");
		run.Check(ledger.Total() == 0, "transfer_money: ledger total stays zero");

		// 把大额注资退回去，别影响后面的检查。
		transfer("citizen", "", "outside", "", "3000000 * 1000.0");
		world.player->SetControlledName(previousPlayer);
	}

	// 剧情角色的住处和工作：入户、独占赶人、record_object的reserved、房租和服务跳过、hire_npc、裁员跳过。
	void CheckStoryResidents(TestWorld& world) {
		TestRun& run = TestRun::Get();
		Society& society = *world.society;
		Map& map = *world.map;
		const string previousPlayer = world.player->GetControlledName();
		world.player->SetControlledName("");

		// 一间住着普通人的住宅，和两个临时设成剧情角色的市民(都不住在这里、也没有配偶子女)。
		Room* home = nullptr;
		for (const auto& [name, building] : map.GetBuildings()) {
			for (Room* room : building->GetRooms()) {
				if (!room || !room->IsResidence()) continue;
				if (!home && room->HasActiveResident() && room->Rent() > 0) home = room;
			}
		}
		vector<Citizen*> actors;
		for (Citizen* citizen : world.populace->GetCitizens()) {
			if (home && actors.size() < 2 && citizen->IsActive() && citizen->GetRoom() && citizen->GetRoom() != home && citizen != home->GetOwner() && !citizen->GetSpouse() &&
				citizen->GetChildren().empty() && citizen->GetHousehold() && citizen->GetHousehold()->GetMembers().size() == 1) actors.push_back(citizen);
		}
		if (!home || actors.size() < 2) {
			run.Note("no occupied home or fewer than two single citizens, story residents not exercised");
			world.player->SetControlledName(previousPlayer);
			return;
		}
		for (Citizen* actor : actors) actor->SetInSimulation(false);

		ScriptContext context;
		context.system = world.story->GetSystemScript();
		context.global = world.story->GetGlobalScript();
		Script holder(&Registry::Get().GetScriptFactory(), "");
		context.self = &holder;

		// 独占：普通住户整户搬走，工作脚本的home跟着变；第二个剧情角色独占时不赶第一个。
		const vector<Household*> before = home->GetHouseholds();
		vector<vector<Citizen*>> families;
		for (const Household* household : before) {
			vector<Citizen*> family;
			for (Citizen* member : household->GetMembers()) if (member->IsActive()) family.push_back(member);
			families.push_back(family);
		}
		const vector<Citizen*> moved = map.EvictResidents(home, nullptr);
		bool together = true, jobsUpdated = true;
		size_t expected = 0;
		for (const vector<Citizen*>& family : families) {
			expected += family.size();
			for (Citizen* member : family) {
				together &= member->GetRoom() != home && member->GetRoom() == family[0]->GetRoom() && member->GetRoom()->IsResidence();
				if (Job* job = member->GetJob(); job && job->GetScript()) {
					const ValueType* address = job->GetScript()->FindValue("home");
					jobsUpdated &= address && ToString(*address) == member->GetRoom()->GetAddress();
				}
			}
		}
		run.Check(expected > 0 && moved.size() == expected && together && home->GetHouseholds().empty(),
			"exclusive home: every household moves out together to another residence", to_string(moved.size()) + "/" + to_string(expected));
		run.Check(jobsUpdated, "exclusive home: the job scripts of evicted residents get the new home address");
		map.MoveCitizen(actors[0], home);
		run.Check(map.EvictResidents(home, nullptr).empty() && actors[0]->GetRoom() == home, "exclusive home: a story character is never evicted");
		map.MoveCitizen(actors[1], home);
		run.Check(home->HasStoryResident() && home->GetHouseholds().size() == 2, "two story characters share a home as separate households");

		// record_object：reserved只对住着剧情角色的房间为真，脚本里能直接用!取反。
		// 让第二个剧情角色先住进排序后的第一间，policy=first一定取到它，"有人占"这一边才测得到。
		auto record = [&](const char* policy) {
			map.ApplyChange(make_unique<RecordObjectChange>("\"room\"", "\"" + home->GetType() + "\"", policy, "self.user.r").get(), context);
			return map.LocateRoom(ToString(*holder.FindValue("user.r")));
		};
		Room* firstRoom = record("\"first\"");
		if (firstRoom) map.MoveCitizen(actors[1], firstRoom);
		run.Check(firstRoom && record("\"first\"") == firstRoom && !EvaluateExpressionBool("!$$self.user.r.reserved", context),
			"record_object: reserved is true for a story character's home");
		map.MoveCitizen(actors[1], home);
		int reservedWrong = 0, reservedSeen = 0;
		for (int i = 0; i < 200; i++) {
			map.ApplyChange(make_unique<RecordObjectChange>("\"room\"", "\"" + home->GetType() + "\"", "\"random\"", "self.user.r").get(), context);
			const string address = ToString(*holder.FindValue("user.r"));
			const Room* room = map.LocateRoom(address);
			const bool free = EvaluateExpressionBool("!$$self.user.r.reserved", context);
			if (!room || free == room->HasStoryResident()) reservedWrong++;
			if (!free) reservedSeen++;
		}
		run.Check(reservedWrong == 0, "record_object: reserved tells whether a story character lives in the room",
			to_string(reservedWrong) + " wrong, " + to_string(reservedSeen) + " reserved");

		// 房租：只住剧情角色的房子不收租；合住时普通住户照旧付全额。
		Ledger& ledger = society.GetLedger();
		const Time now = *world.player->GetTime();
		const int64_t actorCash = society.SpendableOf(actors[0]) + society.SpendableOf(actors[1]);
		const RentReport alone = Settlement::PayRents(society, { home }, now);
		run.Check(alone.rentPaid == 0 && society.SpendableOf(actors[0]) + society.SpendableOf(actors[1]) == actorCash, "a home with only story characters pays no rent");
		if (!families[0].empty()) {
			for (Citizen* member : families[0]) map.MoveCitizen(member, home);
			const RentReport shared = Settlement::PayRents(society, { home }, now);
			run.Check(shared.rentPaid == home->Rent() && society.SpendableOf(actors[0]) + society.SpendableOf(actors[1]) == actorCash,
				"ordinary residents sharing a home with story characters still pay the full rent");
			// 全城没有空房：去和别的普通住户合住，不会挑中剧情角色的房子。临时在每间空房里记上剧情角色一户，当成都住满了。
			vector<Room*> filled;
			while (Room* vacant = map.PickVacantResidence()) {
				vacant->AddHousehold()->AddMember(actors[1]);
				filled.push_back(vacant);
			}
			const vector<Citizen*> crowded = map.EvictResidents(home, nullptr);
			Room* sharedHome = families[0][0]->GetRoom();
			run.Check(crowded.size() == families[0].size() && sharedHome != home && !sharedHome->HasStoryResident() && sharedHome->GetHouseholds().size() >= 2,
				"exclusive home: without a vacant home the residents share one with ordinary residents", to_string(filled.size()) + " vacancies filled");
			for (Room* vacant : filled) vacant->RemoveResident(actors[1]);
			for (Citizen* member : families[0]) map.MoveCitizen(member, home);
			// 玩家正在操控的市民所在的户不赶。
			run.Check(map.EvictResidents(home, families[0][0]).empty() && families[0][0]->GetRoom() == home, "exclusive home: the player's household stays");
		}

		// 入职：没有公司的房间、倒闭的公司不入职；办公房间的地址优先安排在那一间；满员时顶替普通员工。
		auto quote = [](const string& text) { return "\"" + text + "\""; };
		auto hire = [&](Citizen* citizen, const string& workplace) {
			return Economy::ApplyHireNpc(society, world.map, world.populace, world.player, HireNpcChange(quote(citizen->GetName()), quote(workplace)), context);
		};
		Job* staffed = nullptr;
		Organization* company = nullptr;
		for (Organization* organization : society.GetOrganizations()) {
			if (organization->IsBankrupt()) continue;
			for (Job* job : organization->GetJobs()) {
				if (staffed || !job->IsOpen() || !job->GetOccupant() || !job->GetPosition()) continue;
				staffed = job;
				company = organization;
			}
		}
		if (staffed) {
			const string address = staffed->GetPosition()->GetAddress();
			Job* oldJob = actors[0]->GetJob();
			run.Check(!hire(actors[0], home->GetAddress()) && actors[0]->GetJob() == oldJob, "hire_npc: a room without an organization changes nothing");
			company->SetBankrupt(true);
			run.Check(!hire(actors[0], address) && actors[0]->GetJob() == oldJob, "hire_npc: a bankrupt organization changes nothing");
			company->SetBankrupt(false);

			// 把这间房填满，入职必须顶替一名普通员工。
			vector<Job*> roomJobs;
			for (Job* job : company->GetJobs()) if (job->IsOpen() && job->GetPosition() == staffed->GetPosition()) roomJobs.push_back(job);
			for (Citizen* citizen : world.populace->GetCitizens()) {
				if (!citizen->IsActive() || !citizen->IsInSimulation() || citizen->GetJob()) continue;
				for (Job* job : roomJobs) {
					if (job->GetOccupant()) continue;
					job->SetOccupant(citizen);
					citizen->SetJob(job);
					break;
				}
			}
			vector<Citizen*> workers;
			for (Job* job : roomJobs) if (job->GetOccupant()) workers.push_back(job->GetOccupant());
			const bool full = workers.size() == roomJobs.size();
			run.Check(hire(actors[0], address) && actors[0]->GetJob() && actors[0]->GetJob()->GetPosition() == staffed->GetPosition() &&
				actors[0]->GetJob()->GetOccupant() == actors[0] && (!oldJob || oldJob == actors[0]->GetJob() || oldJob->GetOccupant() != actors[0]),
				"hire_npc: a story character gets a position in the given room and leaves the old job");
			int replaced = 0;
			for (Citizen* worker : workers) if (worker != actors[0] && !worker->GetJob()) replaced++;
			run.Check(replaced == (full && find(workers.begin(), workers.end(), actors[0]) == workers.end() ? 1 : 0),
				"hire_npc: one ordinary worker is replaced only when the room is full", to_string(replaced));
			RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
			JsonValue params(DATA_OBJECT);
			params["name"] = actors[0]->GetName();
			run.Check(request.Get("citizen workplace", params) == RequestStatus::Ok && request.GetResponse()["address"].AsString() == address,
				"hire_npc: citizen workplace reports the new position");
			Job* kept = actors[0]->GetJob();
			run.Check(hire(actors[0], address) && actors[0]->GetJob() == kept, "hire_npc: hiring someone already there changes nothing");

			// 裁员：岗位计划清空，普通员工全裁，剧情角色留下。
			OrganizationMod* mod = company->GetMod();
			const vector<Vacancy> plan(mod->vacancies.begin(), mod->vacancies.end());
			for (Vacancy& vacancy : mod->vacancies) vacancy.room[0] = '?'; // 房间名对不上=这条计划作废，不改mod容器的长度
			company->ReconcileJobs();
			int others = 0;
			for (Job* job : company->GetJobs()) if (job->GetOccupant() && job->GetOccupant() != actors[0]) others++;
			run.Check(actors[0]->GetJob() == kept && kept->IsOpen() && others == 0, "layoffs skip story characters", to_string(others) + " others left");
			for (size_t i = 0; i < plan.size(); i++) mod->vacancies[i].room[0] = plan[i].room[0];
			company->ReconcileJobs();
		}
		else run.Note("no staffed job, hire_npc not exercised");
		run.Check(ledger.Total() == 0, "ledger total stays zero with story residents");

		for (Citizen* actor : actors) actor->SetInSimulation(true);
		world.player->SetControlledName(previousPlayer);
	}

	// 运行时新建脚本的game_start补发队列(Core/story/script.md)：关闭时新建的不登记；打开后新建的按顺序登记，析构自动摘掉；关闭清空。
	void CheckScriptStartQueue() {
		TestRun& run = TestRun::Get();
		ScriptFactory* factory = &Registry::Get().GetScriptFactory();
		const bool wasEnabled = Script::IsStartQueueEnabled();
		Script::SetStartQueueEnabled(false);
		{
			Script before(factory, "");
			Script::SetStartQueueEnabled(true);
			Script* first = new Script(factory, "");
			Script* removed = new Script(factory, "");
			Script* last = new Script(factory, "");
			delete removed;
			Script* popped1 = Script::PopPendingStart();
			Script* popped2 = Script::PopPendingStart();
			Script* popped3 = Script::PopPendingStart();
			run.Check(popped1 == first && popped2 == last && popped3 == nullptr,
				"start queue: scripts created after enabling are queued in order, a deleted one is removed, one created before is not");
			Script* leftover = new Script(factory, "");
			Script::SetStartQueueEnabled(false);
			run.Check(Script::PopPendingStart() == nullptr, "start queue: disabling clears the queue");
			delete first;
			delete last;
			delete leftover;
		}
		Script::SetStartQueueEnabled(wasEnabled);
	}

	// 请求路由表(Core/common/implement.md)：每种type都是两个小写英文词；未知类型404、方法不对405、缺域503、缺参数400。
	void CheckRequestRoutes(TestWorld& world) {
		TestRun& run = TestRun::Get();
		auto twoWords = [](const string& type) {
			const size_t space = type.find(' ');
			if (space == string::npos || space == 0 || space + 1 >= type.size() || type.find(' ', space + 1) != string::npos) return false;
			for (char c : type) if (c != ' ' && !(c >= 'a' && c <= 'z')) return false;
			return true;
		};
		string bad;
		const vector<string> gets = RequestImplement::GetTypes();
		const vector<string> posts = RequestImplement::PostTypes();
		for (const string& type : gets) if (!twoWords(type)) bad += "GET \"" + type + "\" ";
		for (const string& type : posts) if (!twoWords(type)) bad += "POST \"" + type + "\" ";
		run.Check(bad.empty() && !gets.empty() && !posts.empty(), "every request type is two lowercase words", bad);
		run.Metric("request.get_types", static_cast<double>(gets.size()), "");
		run.Metric("request.post_types", static_cast<double>(posts.size()), "");

		RequestImplement request(world.map, world.populace, world.society, world.story, world.industry, world.traffic, world.player);
		run.Check(request.Get("no such") == RequestStatus::NotFound && !request.GetResponse()["error"].AsString().empty(),
			"an unknown request type is 404 with an error");
		run.Check(request.Get("sms reply") == RequestStatus::MethodNotAllowed && request.Post("game time") == RequestStatus::MethodNotAllowed,
			"using the wrong method is 405");
		run.Check(request.Get("resource path") == RequestStatus::BadRequest, "a missing required parameter is 400");
		run.Check(request.Get("game time") == RequestStatus::Ok && !request.GetResponse()["date"].AsString().empty() &&
			request.GetResponse()["error"].IsNull(), "a successful request has data and no error");

		RequestImplement empty(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
		run.Check(empty.Get("game time") == RequestStatus::Unavailable && empty.Get("random room") == RequestStatus::Unavailable &&
			empty.Get("product info") == RequestStatus::Unavailable && empty.Get("random citizen") == RequestStatus::Unavailable,
			"a request whose domain is missing is 503");
		run.Check(empty.Post("screen capture") == RequestStatus::Unavailable, "screen capture without an injected handler is 503");
	}

	// 读档中途失败(段被截断)时，各域已经建出来的对象都要释放；写到别处的(地图上的房主/住户/在场的人、
	// 车位、房间里的物品，市民身上的岗位)要撤回，否则整次读档失败收尾时会留着悬空指针。
	void CheckDomainLoadFailureCleanup(TestWorld& world) {
		TestRun& run = TestRun::Get();
		const SaveArchive full = SaveGame::BuildArchive(ToSaveWorld(world));
		// half=截掉后一半；否则只少最后一个字节(这一段前面写的东西都已经做完，最后一次读才失败)。
		auto cut = [&](const char* name, bool half) {
			SaveArchive copy = full;
			if (const SaveSection* section = full.Find(name)) {
				SaveSection shorter = *section;
				shorter.data.resize(half ? shorter.data.size() / 2 : (shorter.data.empty() ? 0 : shorter.data.size() - 1));
				copy.SetSection(move(shorter));
			}
			return copy;
		};
		auto has = [&](const char* name) { return full.Find(name) != nullptr; };
		const SaveArchive mapHalf = cut(SAVE_SECTION_MAP_STRUCTURES, true);
		const SaveArchive mapTail = cut(SAVE_SECTION_MAP_STRUCTURES, false);
		const SaveArchive populaceTail = cut(SAVE_SECTION_POPULACE, false);
		const SaveArchive societyTail = cut(SAVE_SECTION_SOCIETY, false);
		const SaveArchive politTail = cut(SAVE_SECTION_POLIT, false);
		const SaveArchive trafficTail = cut(SAVE_SECTION_TRAFFIC, false);
		const SaveArchive playerTail = cut(SAVE_SECTION_PLAYER, false);
		const SaveArchive industryTail = cut(SAVE_SECTION_INDUSTRY, false);

		string error;
		Map* map = MapSaveCodec::Load(full, error);
		run.Check(map != nullptr, "load failure: the full map loads", error);
		if (!map) return;
		run.Check(MapSaveCodec::Load(mapHalf, error) == nullptr, "load failure: a map with half its structures fails");
		run.Check(MapSaveCodec::Load(mapTail, error) == nullptr, "load failure: a map missing its last byte fails");

		struct MapWrites {
			size_t owners = 0, households = 0, occupants = 0, slotsTaken = 0, roomAssets = 0;
			bool operator==(const MapWrites& o) const {
				return owners == o.owners && households == o.households && occupants == o.occupants &&
					slotsTaken == o.slotsTaken && roomAssets == o.roomAssets;
			}
		};
		auto countWrites = [&]() {
			MapWrites w;
			for (const auto& [name, zone] : map->GetZones()) if (zone->GetOwner()) w.owners++;
			for (const auto& [name, building] : map->GetBuildings()) {
				if (building->GetOwner()) w.owners++;
				for (Room* room : building->GetRooms()) {
					if (room->GetOwner()) w.owners++;
					w.households += room->GetHouseholds().size();
					w.occupants += room->GetOccupants().size();
					w.roomAssets += room->GetAssets().size();
					for (const ParkingSlot* slot : room->GetParkingSlots()) {
						if (slot->parkedVehicle || slot->reservedBy) w.slotsTaken++;
					}
				}
			}
			return w;
		};
		const MapWrites pristine = countWrites();

		vector<pair<JobExperience*, int>> pending;
		if (has(SAVE_SECTION_POPULACE)) {
			run.Check(PopulaceSaveCodec::Load(populaceTail, *map, pending, error) == nullptr && pending.empty(),
				"load failure: a truncated populace section fails", error);
			run.Check(countWrites() == pristine, "load failure: a failed populace load takes back its owners, households and occupants");
		}
		Populace* populace = PopulaceSaveCodec::Load(full, *map, pending, error);
		run.Check(populace != nullptr, "load failure: the same map still takes the full populace afterwards", error);
		Society* society = nullptr;
		if (populace) {
			auto employed = [&]() {
				size_t n = 0;
				for (const Citizen* citizen : populace->GetCitizens()) if (citizen->GetJob()) n++;
				return n;
			};
			const size_t employedBefore = employed();
			if (has(SAVE_SECTION_SOCIETY)) {
				run.Check(SocietySaveCodec::Load(societyTail, *map, *populace, pending, error) == nullptr,
					"load failure: a truncated society section fails", error);
				run.Check(employed() == employedBefore, "load failure: a failed society load takes back the citizens' jobs",
					to_string(employed()) + " employed, " + to_string(employedBefore) + " before");
			}
			society = SocietySaveCodec::Load(full, *map, *populace, pending, error);
			run.Check(society != nullptr, "load failure: the full society loads after a failed one", error);
		}
		const MapWrites withPopulace = countWrites();
		if (has(SAVE_SECTION_TRAFFIC)) {
			run.Check(TrafficSaveCodec::Load(trafficTail, *map, error) == nullptr, "load failure: a truncated traffic section fails", error);
			run.Check(countWrites() == withPopulace, "load failure: a failed traffic load frees the parking slots it took");
		}
		if (has(SAVE_SECTION_PLAYER)) {
			run.Check(PlayerSaveCodec::Load(playerTail, *map, error) == nullptr, "load failure: a truncated player section fails", error);
			run.Check(countWrites() == withPopulace, "load failure: a failed player load takes its assets back out of the rooms");
		}
		if (has(SAVE_SECTION_INDUSTRY)) {
			run.Check(IndustrySaveCodec::Load(industryTail, *map, error) == nullptr, "load failure: a truncated industry section fails", error);
		}
		if (has(SAVE_SECTION_POLIT) && populace && society) {
			run.Check(PolitSaveCodec::Load(politTail, *map, *populace, *society, error) == nullptr, "load failure: a truncated polit section fails", error);
		}

		// 泄漏看不见，只能反复失败读档看进程私有内存涨不涨。修之前每轮漏两张整图加一个交通域，
		// 所以门槛按一张图的内存开销定。
		auto failAll = [&]() {
			delete MapSaveCodec::Load(mapHalf, error);
			delete MapSaveCodec::Load(mapTail, error);
			vector<pair<JobExperience*, int>> scratch;
			if (has(SAVE_SECTION_POPULACE)) delete PopulaceSaveCodec::Load(populaceTail, *map, scratch, error);
			if (populace && has(SAVE_SECTION_SOCIETY)) delete SocietySaveCodec::Load(societyTail, *map, *populace, pending, error);
			if (has(SAVE_SECTION_TRAFFIC)) delete TrafficSaveCodec::Load(trafficTail, *map, error);
			if (has(SAVE_SECTION_PLAYER)) delete PlayerSaveCodec::Load(playerTail, *map, error);
			if (has(SAVE_SECTION_INDUSTRY)) delete IndustrySaveCodec::Load(industryTail, *map, error);
			if (populace && society && has(SAVE_SECTION_POLIT)) delete PolitSaveCodec::Load(politTail, *map, *populace, *society, error);
		};
		const double beforeProbe = ReadProcessMemory().privateMB;
		Map* probe = MapSaveCodec::Load(full, error);
		const double mapCost = ReadProcessMemory().privateMB - beforeProbe;
		delete probe;
		// 先让堆长到稳定大小。堆不一定把释放的页还给系统，总增长会有十几MB的抖动(同一种子两次运行
		// 0MB/19MB都见过)，所以按每轮平均增长判断：漏的话每轮至少两张图，不漏时抖动摊到每轮很小。
		failAll();
		failAll();
		const double before = ReadProcessMemory().privateMB;
		constexpr int kRounds = 4;
		for (int i = 0; i < kRounds; i++) failAll();
		const double growth = ReadProcessMemory().privateMB - before;
		const double perRound = growth / kRounds;
		run.Metric("one loaded map memory", mapCost, "MB");
		run.Metric("failed loads memory growth", growth, "MB");
		const double limit = max(4.0, mapCost * 0.25);
		run.Check(perRound < limit, "load failure: repeated failed loads do not leak",
			to_string(perRound) + " MB per round over " + to_string(kRounds) + " rounds, limit " + to_string(limit) + " MB");

		delete society;
		delete populace;
		delete map;
	}
}

void SaveSuiteBody(TestWorld& world, const TestOptions& options) {
	(void)options;
	TestRun& run = TestRun::Get();
	AdvanceDays(world, 5); // 让存档里有行驶/计时器/账本流水，而不是刚生成的状态

	RecordMemory("save: before archive");
	const SaveWorld saveWorld = ToSaveWorld(world);
	const SaveArchive first = SaveGame::BuildArchive(saveWorld);
	RecordMemory("save: after one archive"); // 一份存档(各段字节)的内存开销
	const SaveArchive second = SaveGame::BuildArchive(saveWorld);
	const string different = FirstDifferentSection(first, second);
	run.Check(different.empty(), "saving twice without changes gives identical sections", different);

	CheckArchiveContainer(first);
	CheckRandomRestore(world);
	CheckPopulaceRoundTrip(world);
	CheckPolitRoundTrip(world);
	CheckFurnitureRoundTrip(world);
	CheckElevatorRoundTrip(world);
	CheckGroundAssetRoundTrip(world);
	CheckRoomYawConvention(world);
	CheckSocietyRoundTrip(world);
	CheckMusic(world);
	CheckSms(world);
	CheckGlobalSettings(world);
	CheckCanvasPrimitives();
	CheckCanvasSessionReset();
	CheckDeductLeavesEmptyUntilCleanup();
	CheckNavigation(world);
	CheckRequestRoutes(world);
	CheckScriptStartQueue();
	CheckScriptChangesAndRemoval(world, options);
	CheckSubsequenceActivationOnce(options);
	CheckScriptRequests(world, options);
	CheckTransferMoney(world, options);
	CheckStoryResidents(world);
	CheckScriptLoadFailureCleanup(options);
	CheckCrossFileDuplicateMilestones(world, options);
	CheckDomainLoadFailureCleanup(world);
	RecordMemory("save: after round trips"); // 回环重建的域如果没释放会在这里涨
	CheckSleepiness(world); // 会推进世界时间，放最后
}

void RunSaveSuite(const TestOptions& options) {
	TestRun::Get().Begin("save", 0, options.selfCommand + " --suite save");
	RunSuiteInChildren(options.OneSeedInQuick(), "save", options.EffectiveMapSize());
}
