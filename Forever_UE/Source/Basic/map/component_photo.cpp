#include "component_photo.h"

using namespace std;

int PhotoComponent::count = 0;

PhotoComponent::PhotoComponent() : id(count++) {
}

const char* PhotoComponent::GetName() {
	name = "PhotoComponent" + to_string(id);
	return name.data();
}
