#include "component_church.h"

using namespace std;

int ChurchComponent::count = 0;

ChurchComponent::ChurchComponent() : id(count++) {
}

const char* ChurchComponent::GetName() {
	name = "ChurchComponent" + to_string(id);
	return name.data();
}
