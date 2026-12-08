#include "component_ranch.h"

using namespace std;

int RanchComponent::count = 0;

RanchComponent::RanchComponent() : id(count++) {
}

const char* RanchComponent::GetName() {
	name = "RanchComponent" + to_string(id);
	return name.data();
}
