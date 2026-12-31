#include "component_clothing_luxury.h"

using namespace std;

int LuxuryClothingComponent::count = 0;

LuxuryClothingComponent::LuxuryClothingComponent() : id(count++) {
}

const char* LuxuryClothingComponent::GetName() {
	name = "LuxuryClothingComponent" + to_string(id);
	return name.data();
}
