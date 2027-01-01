#pragma once

#include "class.h"

#include <string>
#include <vector>


class ScriptFactory;

// 一台电梯的轿厢，状态和行程积分全在Core、UE层只负责摆放。和门口(ElevatorFront，front.h)是对称的两个实体，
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
		float inCruiseSpeed, float inEaseSeconds,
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

	// 当前所在层：停着时就是停靠层；运行中随高度经过各层楼面实时更新(取楼面基准高度不高于currentZ的最高层，夹到本电梯范围)。
	int GetCurrentLevel() const { return currentLevel; }
	bool IsMoving() const { return moving; }
	int GetTargetLevel() const { return targetLevel; }
	// 轿厢当前高度(地图单位)：停着时是currentLevel的楼层基准高度，运行中是Core积分出的连续位置；UE只读来摆表现。
	float GetCurrentZ() const { return currentZ; }

	// 让电梯前往level(夹到[min,max])。运行中再次Launch=改目标，当前高度和速度都保留(同向继续、反向先减速再反转)；已经停在这一层
	// 时什么都不做。
	void Launch(int level);

	// Core推进行程：按speed/ease积分当前高度与速度，随高度实时更新currentLevel，到站收尾。
	// 正常帧传帧时长，跳时间传这一步跳过的游戏时长；不依赖任何UE Actor。
	void Advance(double deltaSeconds);
	// 当前竖直速度(地图单位/秒，向上为正)，运行中由Core积分；中途改目标时保留，保证速度连续。不存档。
	float GetVelocity() const { return velocity; }
	float GetCruiseSpeed() const { return cruiseSpeed; }
	float GetEaseSeconds() const { return easeSeconds; }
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
	int targetLevel = 0;
	float velocity = 0.f;
	float cruiseSpeed = 0.6f;
	float easeSeconds = 1.5f;

	void UpdateLevelFromPosition();

	Script* script = nullptr;
	std::vector<std::string> options;
};
