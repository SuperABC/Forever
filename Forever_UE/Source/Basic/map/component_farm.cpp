#include "component_farm.h"

using namespace std;

int FarmComponent::count = 0;

FarmComponent::FarmComponent() : id(count++) {
}

const char* FarmComponent::GetName() {
	name = "FarmComponent" + to_string(id);
	return name.data();
}
