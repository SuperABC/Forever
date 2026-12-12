#include "component_massage.h"

using namespace std;

int MassageComponent::count = 0;

MassageComponent::MassageComponent() : id(count++) {
}

const char* MassageComponent::GetName() {
	name = "MassageComponent" + to_string(id);
	return name.data();
}
