#pragma once

#include "class.h"

#include <string>
#include <vector>


class ScriptFactory;

// 一台电梯的轿厢，状态全在Core、UE层只负责摆放和推进行程。和门口(ElevatorFront，front.h)是对称的两个实体，
// 各挂一份Script、各管一张选项表。楼层用人类直觉层号(0=1楼，负数=地下)，详见cabin.md
class ElevatorCabin {
	// 存档：MapSaveCodec直接读写私有字段(map.md)。
	friend class MapSaveCodec;

public:
	// @interactName: 全局唯一的交互名("<building名> 电梯<n>轿厢")，脚本里的$$self.name、交互选项、
	//                launch_elevator都按它找这台轿厢
	// @specIndex: 在building->GetElevators()里对应第几条spec
	// @initialZ: 初始楼层(currentLevel)的楼层基准高度
	ElevatorCabin(Building* building, int specIndex, const std::string& interactName, int shaftIndex,
		int minLevel, int maxLevel, int initialLevel, float initialZ,
		const std::string& scriptModName, const std::vector<std::string>& milestoneNames, ScriptFactory* scriptFactory);
	~ElevatorCabin(); // delete script

	Building* GetBuilding() const { return building; }
	int GetSpecIndex() const { return specIndex; }
	const std::string& GetInteractName() const { return interactName; }
	int GetShaftIndex() const { return shaftIndex; }
	int GetMinLevel() const { return minLevel; }
	int GetMaxLevel() const { return maxLevel; }

	// 同一台电梯的门口(Building::BuildElevators/读档时关联，不持有)；关联时把门口的交互名写进脚本变量self.front。
	ElevatorFront* GetFront() const { return front; }
	void SetFront(ElevatorFront* front);

	// 停着时所在的楼层；运行中是出发前所在的楼层(到站时才更新成targetLevel)。
	int GetCurrentLevel() const { return currentLevel; }
	bool IsMoving() const { return moving; }
	int GetTargetLevel() const { return targetLevel; }
	float GetFromZ() const { return fromZ; }
	float GetElapsed() const { return elapsed; }
	// 轿厢当前高度——停着时是currentLevel的楼层基准高度，运行中由UE层每帧写回(SetCurrentZ)。
	float GetCurrentZ() const { return currentZ; }

	// 让电梯前往level(夹到[min,max])。运行中再次Launch=改目标，当前高度和速度都保留(同向继续、反向先减速再反转)；已经停在这一层
	// 时什么都不做。
	void Launch(int level);

	// UE层推进行程用：累加本次行程时间、写回当前高度、到站。
	void Advance(float deltaSeconds) { elapsed += deltaSeconds; }
	void SetCurrentZ(float z) { currentZ = z; }
	// 当前竖直速度(地图单位/秒，向上为正)，运行中由UE层每帧写回；中途改目标(Launch)时保留，保证速度连续。
	// 不存档：读档后从静止重新起步。
	float GetVelocity() const { return velocity; }
	void SetVelocity(float v) { velocity = v; }
	void Arrive(float targetZ);

	Script* GetScript() const { return script; }
	const std::vector<std::string>& GetOptions() const { return options; }
	void AddOption(const std::string& option);
	void RemoveOption(const std::string& option);

private:
	Building* building = nullptr;
	int specIndex = 0;
	std::string interactName;
	int shaftIndex = 0;
	int minLevel = 0;
	int maxLevel = 0;
	ElevatorFront* front = nullptr;

	int currentLevel = 0;
	float currentZ = 0.f;
	bool moving = false;
	float fromZ = 0.f;
	int targetLevel = 0;
	float elapsed = 0.f;
	float velocity = 0.f;

	Script* script = nullptr;
	std::vector<std::string> options;
};
