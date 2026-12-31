#include "job_mod.h"

#include "story/change.h"

JobMod::~JobMod() {
	for (Change* change : changes) delete change;
	changes.clear();
}
