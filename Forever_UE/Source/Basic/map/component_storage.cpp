#include "component_storage.h"

using namespace std;

int StorageComponent::count = 0;

StorageComponent::StorageComponent() : id(count++) {
}

const char* StorageComponent::GetName() {
	name = "StorageComponent" + to_string(id);
	return name.data();
}
