#include "component_stall.h"

using namespace std;

int StallComponent::count = 0;

StallComponent::StallComponent() : id(count++) {
}

const char* StallComponent::GetName() {
	name = "StallComponent" + to_string(id);
	return name.data();
}
