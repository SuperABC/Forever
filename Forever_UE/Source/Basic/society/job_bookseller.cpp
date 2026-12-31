#include "job_bookseller.h"

#include "common/json.h"

using namespace std;

int BooksellerJob::count = 0;

BooksellerJob::BooksellerJob() : id(count++) {
}

const char* BooksellerJob::GetName() {
	name = "BooksellerJob" + to_string(id);
	return name.data();
}

void BooksellerJob::SetProperty() {
	milestoneNames = { "job_bookseller" };
}

void BooksellerJob::DailyPlan(const Time&, RequestHandle*) {
	// 上下班由job_bookseller.script的计时器驱动，这里不排任何C++节点(plans保持为空)。
}
