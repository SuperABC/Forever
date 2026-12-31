#include "component_market.h"

using namespace std;

int MarketComponent::count = 0;

MarketComponent::MarketComponent() : id(count++) {
}

const char* MarketComponent::GetName() {
	name = "MarketComponent" + to_string(id);
	return name.data();
}
