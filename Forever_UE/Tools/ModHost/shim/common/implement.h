#pragma once

// ModHost / ModWeb 专用垫片：Core/player/phone.cpp 的入口收 Core 的 RequestImplement*，调app期间用 RequestSourceScope
// 给请求标上来源(手机)。这里提供只含"来源"这部分的最小 RequestImplement，没有 Core 的路由表、各个域和 Fail 等工具函数，
// 让 phone.cpp 原样编译进独立验证程序而不用链接整个 Core。ModHost 的 StubRequest 继承它，自己实现 Get/Post。
// 和 Core 的 common/implement.h 里同名的几样保持一致(改那边的这几样要同步这里)。
// 注意：include路径里必须让本目录排在Source/Core之前(同 registry.h)。

#include "common/handle.h"

#include <string>

inline constexpr const char* kRequestSourcePhone = "phone";

class RequestImplement : public RequestHandle {
public:
	void SetSource(const std::string& source) { this->source = source; }
	const std::string& GetSource() const { return source; }

private:
	std::string source;
};

class RequestSourceScope {
public:
	RequestSourceScope(RequestImplement* target, const char* source) : request(target) {
		if (!request) return;
		previous = request->GetSource();
		request->SetSource(source ? source : "");
	}
	~RequestSourceScope() {
		if (request) request->SetSource(previous);
	}
	RequestSourceScope(const RequestSourceScope&) = delete;
	RequestSourceScope& operator=(const RequestSourceScope&) = delete;

private:
	RequestImplement* request = nullptr;
	std::string previous;
};
