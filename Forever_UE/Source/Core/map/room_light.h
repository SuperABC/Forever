#pragma once

#include "class.h"

#include "common/utility.h"

#include <cstddef>
#include <vector>


// 全城每个房间灯的亮度(0~1)：RoomMod::GetLightBrightness决定，这里负责什么时候去问、把时间和人数备好，见room_light.md。
// 亮度随时能重算，不存档。
class RoomLights {
public:
	// 每帧调一次：玩家所在(和刚离开)的房间每次都算，其余每帧轮一批；第一次全部算完。亮度变了的房间追加进changed。
	// controlled是玩家正在操控的市民，不算进市民数(Core里他的所在房间不跟着玩家走)；playerRoom是玩家此刻所在的房间，可为空。
	// darkWeather：白天但天很暗(云很厚、下大雨大雪)，和夜里一样告诉房间mod"天黑了"；判断在UE的天气表现层(看的是正在显示的云量)。
	void Update(const Map& map, const Time& now, double latitudeDegrees, bool darkWeather, const Citizen* controlled, Room* playerRoom, std::vector<Room*>& changed);

private:
	struct Entry {
		Room* room = nullptr;
		float delayHours = 0.f; // 按时刻开关灯时比别人晚多少，错开
	};
	std::vector<Entry> entries;
	size_t cursor = 0;
	Room* lastPlayerRoom = nullptr;
};
