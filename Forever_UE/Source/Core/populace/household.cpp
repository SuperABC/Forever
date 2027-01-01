#include "populace/household.h"

#include "populace/citizen.h"
#include "populace/experience.h"

#include <algorithm>


using namespace std;

namespace {
	bool Related(const Citizen* a, const Citizen* b) {
		if (!a || !b) return false;
		if (a->GetSpouse() == b || b->GetSpouse() == a) return true;
		for (const Citizen* child : a->GetChildren()) {
			if (child == b) return true;
		}
		for (const Citizen* child : b->GetChildren()) {
			if (child == a) return true;
		}
		// 兄弟姐妹(开局生成写的RELATIVE_SIBLING亲属经历)：没有父母的孤儿兄弟姐妹合住一间时要算一户(2026-12-12)。
		for (const Experience* experience : a->GetExperiences()) {
			if (experience->GetCategory() != RELATIONSHIP_KINSHIP) continue;
			const KinshipExperience* kin = static_cast<const KinshipExperience*>(experience);
			if (kin->GetOther() == b && kin->GetRelativeType() == RELATIVE_SIBLING) return true;
		}
		return false;
	}
}

Household::Household(Room* room) : room(room) {
}

Room* Household::GetRoom() const { return room; }

const vector<Citizen*>& Household::GetMembers() const { return members; }

vector<Citizen*> Household::GetAdults(const Time& now) const {
	vector<Citizen*> adults;
	for (Citizen* member : members) {
		if (member && member->IsActive() && member->GetAge(now) >= kAdultAge) adults.push_back(member);
	}
	return adults;
}

bool Household::HasStoryMember() const {
	for (const Citizen* member : members) {
		if (member && member->IsActive() && !member->IsInSimulation()) return true;
	}
	return false;
}

bool Household::Contains(const Citizen* citizen) const {
	return find(members.begin(), members.end(), citizen) != members.end();
}

bool Household::IsRelatedTo(const Citizen* citizen) const {
	for (const Citizen* member : members) {
		if (Related(member, citizen)) return true;
	}
	return false;
}

void Household::AddMember(Citizen* citizen) {
	if (citizen && !Contains(citizen)) members.push_back(citizen);
}

void Household::RemoveMember(const Citizen* citizen) {
	members.erase(remove(members.begin(), members.end(), citizen), members.end());
}

void Household::Absorb(Household& other) {
	for (Citizen* member : other.members) AddMember(member);
	other.members.clear();
}
