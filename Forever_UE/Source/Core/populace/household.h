#pragma once

#include "class.h"
#include "common/utility.h"

#include <vector>


// 户：住在同一个房间里、彼此有夫妻、父母子女或兄弟姐妹关系（可经第三人间接相连）的一组人。
// 同房间没有亲属关系的人算不同户。Room持有户，户持有成员，详见household.md。
class Household {
public:
	explicit Household(Room* room);

	Room* GetRoom() const;
	const std::vector<Citizen*>& GetMembers() const;
	std::vector<Citizen*> GetAdults(const Time& now) const;

	// 户里有没有不参与模拟的在场成员(剧情角色)。这样的户只由脚本安排：不付房租、不买服务、不会离城、不会被赶走。
	bool HasStoryMember() const;

	bool Contains(const Citizen* citizen) const;
	// citizen和本户任一成员是不是夫妻、父母子女或兄弟姐妹关系。
	bool IsRelatedTo(const Citizen* citizen) const;

	void AddMember(Citizen* citizen);
	// 成员搬走/死亡/离城时移出(Room::RemoveResident调用)。剩下的人即使不再彼此连通也不拆户。
	void RemoveMember(const Citizen* citizen);
	// 并入另一户的全部成员（另一户之后为空，由调用方销毁）。
	void Absorb(Household& other);

private:
	Room* room;
	std::vector<Citizen*> members;
};
