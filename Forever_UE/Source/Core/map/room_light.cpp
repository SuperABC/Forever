#include "room_light.h"

#include "common/daylight.h"
#include "common/error.h"
#include "map/building.h"
#include "map/map.h"
#include "map/room.h"
#include "populace/citizen.h"

#include <algorithm>
#include <functional>

using namespace std;

namespace {
	constexpr size_t kRoomsPerFrame = 500;
	constexpr float kMaxDelayMinutes = 20.f; // 各房间开关灯错开的最大游戏分钟数
}

void RoomLights::Update(const Map& map, const Time& now, double latitudeDegrees, bool darkWeather, const Citizen* controlled, Room* playerRoom, vector<Room*>& changed) {
	const bool first = entries.empty();
	if (first) {
		for (const auto& [name, building] : map.GetBuildings()) {
			if (!building) continue;
			for (Room* room : building->GetRooms()) {
				// 按地址取固定的错开量：同一个房间每天一样，不占随机流。
				if (room) entries.push_back({ room, static_cast<float>(hash<string>()(room->GetAddress()) % 1000) / 1000.f * kMaxDelayMinutes / 60.f });
			}
		}
		if (entries.empty()) return;
	}
	const Daylight::Sun sun = Daylight::Compute(now, latitudeDegrees);
	const float hour = Daylight::HourOf(now);
	auto refresh = [&](Room* room, float delayHours) {
		RoomLightInfo info;
		info.hour = hour - delayHours;
		if (info.hour < 0.f) info.hour += 24.f;
		info.night = darkWeather || sun.IsNight(info.hour);
		info.player = room == playerRoom;
		for (const Citizen* citizen : room->GetOccupants()) if (citizen != controlled) info.citizens++;
		float brightness = 0.f;
		MOD_CALL(room->GetMod(), brightness = room->GetMod()->GetLightBrightness(info));
		brightness = min(1.f, max(0.f, brightness));
		if (brightness == room->GetLightBrightness()) return;
		room->SetLightBrightness(brightness);
		changed.push_back(room);
	};

	const size_t count = first ? entries.size() : min(kRoomsPerFrame, entries.size());
	for (size_t i = 0; i < count; i++) {
		const Entry& entry = entries[cursor];
		cursor = (cursor + 1) % entries.size();
		if (entry.room != playerRoom) refresh(entry.room, entry.delayHours);
	}
	// 玩家进出房间马上反应，不错开。
	if (playerRoom) refresh(playerRoom, 0.f);
	if (lastPlayerRoom && lastPlayerRoom != playerRoom) refresh(lastPlayerRoom, 0.f);
	lastPlayerRoom = playerRoom;
}
