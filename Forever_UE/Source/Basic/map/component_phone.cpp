#include "component_phone.h"

using namespace std;

int PhoneComponent::count = 0;

PhoneComponent::PhoneComponent() : id(count++) {
}

const char* PhoneComponent::GetName() {
	name = "PhoneComponent" + to_string(id);
	return name.data();
}
