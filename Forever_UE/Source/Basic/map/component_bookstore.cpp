#include "component_bookstore.h"

using namespace std;

int BookstoreComponent::count = 0;

BookstoreComponent::BookstoreComponent() : id(count++) {
}

const char* BookstoreComponent::GetName() {
	name = "BookstoreComponent" + to_string(id);
	return name.data();
}
