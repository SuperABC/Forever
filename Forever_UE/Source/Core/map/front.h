#pragma once

#include "class.h"

#include <string>
#include <vector>


class ScriptFactory;

// 一台电梯的门口：电梯开口外一块贯穿这台电梯所有可达楼层的区域，和轿厢(ElevatorCabin，cabin.h)是对称的两个实体，
// 各挂一份Script、各管一张选项表。门口自己没有行程状态，发车靠launch_elevator。详见front.md
class ElevatorFront {
	// 存档：MapSaveCodec直接读写私有字段(map.md)。
	friend class MapSaveCodec;

public:
	// @interactName: 全局唯一的交互名("<building名> 电梯<n>门口")，脚本里的$$self.name、交互选项都按它找这个门口；
	//                launch_elevator填它也认，按它找到对应的轿厢
	// @specIndex: 在building->GetElevators()里对应第几条spec
	ElevatorFront(Building* building, int specIndex, const std::string& interactName, int minLevel, int maxLevel,
		const std::string& scriptModName, const std::vector<std::string>& milestoneNames, ScriptFactory* scriptFactory);
	~ElevatorFront(); // delete script

	Building* GetBuilding() const { return building; }
	int GetSpecIndex() const { return specIndex; }
	const std::string& GetInteractName() const { return interactName; }
	int GetMinLevel() const { return minLevel; }
	int GetMaxLevel() const { return maxLevel; }

	// 同一台电梯的轿厢(不持有)；关联时把轿厢的交互名写进脚本变量self.cabin。
	ElevatorCabin* GetCabin() const { return cabin; }
	void SetCabin(ElevatorCabin* cabin);

	// 玩家进入门口区域时由UE层调用：level是Building::GetLevelAtZ按玩家脚底高度算出的楼层，夹到[min,max]后
	// 写进脚本变量self.floor。点击选项一定晚于进入区域，所以脚本响应选项时读到的就是玩家所在的这一层。
	void SetPlayerFloor(int level);

	Script* GetScript() const { return script; }
	const std::vector<std::string>& GetOptions() const { return options; }
	void AddOption(const std::string& option);
	void RemoveOption(const std::string& option);

private:
	Building* building = nullptr;
	int specIndex = 0;
	std::string interactName;
	int minLevel = 0;
	int maxLevel = 0;
	ElevatorCabin* cabin = nullptr;

	Script* script = nullptr;
	std::vector<std::string> options;
};
