#include "party_common.h"

#include "common/json.h"
#include "common/utility.h"


using namespace std;

string PickRandomMeetingRoom(RequestHandle* request) {
	if (!request) return string();
	JsonValue params(DATA_OBJECT);
	params["type"] = "room_meeting";
	if (request->Get("random room", params) != RequestStatus::Ok) return string();
	return request->GetResponse()["address"].AsString();
}

void AssignPolicyPowersRandomly(const PartyContext& context, vector<PowerAssignment>& out) {
	out.clear();
	if (context.members.empty()) return;
	for (const PowerInfo& power : context.powers) {
		if (power.policy.empty()) continue;
		PowerAssignment assignment;
		assignment.member = context.members[static_cast<size_t>(GetRandom(static_cast<int>(context.members.size())))];
		assignment.power = power.id;
		out.push_back(assignment);
	}
}
