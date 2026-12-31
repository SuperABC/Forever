# room_light.h / room_light.cpp

## 职责

`RoomLights`(在`Map`里，`GetRoomLights()`)：算全城每个房间的灯该多亮(0~1)，写进`Room::SetLightBrightness`。多亮由房间mod的`RoomMod::GetLightBrightness`决定，这里只管什么时候去问、把时间和人数备好。画面在`Forever/Framework/ForeverRoomLightFrameworkComponent.md`。

## 关键设计

- **`Update(...)`**由UE层每帧调(玩家所在房间和纬度`Map`自己不知道)。第一次把全部房间算完，之后每帧轮`kRoomsPerFrame`(500)个；玩家所在和刚离开的房间每帧都算，进门马上亮。亮度变了的房间放进`changed`，UE只处理这些。
- **给mod的情况`RoomLightInfo`**：钟点(带小数)、天黑没有(夜里`Daylight::Sun::IsNight`，或者UE传进来的`darkWeather`——白天但云很厚、下大雨大雪，暗得要开灯)、房间里几个市民、玩家在不在。玩家操控的市民不算进市民数——Core里他的所在房间不跟着玩家走，玩家另外用`player`表示。
- **错开**：每个房间看到的钟点比真实的晚0~20分钟(`kMaxDelayMinutes`)，按房间地址取，所以每天一样、不占随机流。玩家所在的房间不晚。
- 亮度不存档，读档后第一帧重算。
- **窗户属于哪个房间**：`Building::BuildWindows`建窗时把房间下标记进`windowRooms`(随存档)，`Building::GetWindowRoom(第几扇窗)`查；走廊和楼梯间的窗是空，现在不亮。

## 已知限制

- 封闭阳台(`room_balcony`)是单独的房间，里面没人，所以阳台外面那排窗不亮；离得近时能透过它看见屋里亮着的灯，远处看就是暗的。

## 依赖关系

- 依赖：`common/daylight`、`map/map`、`map/building`、`map/room`、`populace/citizen`。
- 被谁依赖：`Map`、`ForeverRoomLightFrameworkComponent`。
