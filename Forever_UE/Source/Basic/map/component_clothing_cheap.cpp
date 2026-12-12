#include "component_clothing_cheap.h"

using namespace std;

int CheapClothingComponent::count = 0;

CheapClothingComponent::CheapClothingComponent() : id(count++) {
}

const char* CheapClothingComponent::GetName() {
	name = "CheapClothingComponent" + to_string(id);
	return name.data();
}
