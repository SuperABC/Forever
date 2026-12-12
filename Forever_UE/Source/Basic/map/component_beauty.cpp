#include "component_beauty.h"

using namespace std;

int BeautyComponent::count = 0;

BeautyComponent::BeautyComponent() : id(count++) {
}

const char* BeautyComponent::GetName() {
	name = "BeautyComponent" + to_string(id);
	return name.data();
}
