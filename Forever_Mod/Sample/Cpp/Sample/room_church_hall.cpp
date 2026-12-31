#include "room_church_hall.h"

using namespace std;

int ChurchHallRoom::count = 0;

ChurchHallRoom::ChurchHallRoom() : id(count++) {
}

const char* ChurchHallRoom::GetName() {
	name = "ChurchHallRoom" + to_string(id);
	return name.data();
}
