#pragma once

#include "class.h"

#include "common/request_handle.h"
#include "common/json.h"

#include <functional>
#include <string>
#include <vector>


// 一次请求能用到的Core域(都可能为空，处理函数自己检查，缺了返回503)和UE注入的回调。
struct RequestContext {
	Map* map = nullptr;
	Populace* populace = nullptr;
	Society* society = nullptr;
	Story* story = nullptr;
	Industry* industry = nullptr;
	Traffic* traffic = nullptr;
	Player* player = nullptr;
	// "screen capture"的实际执行者：Core看不到UE，由Forever层注入。参数=文件名前缀，返回保存路径(空=失败)。
	std::function<std::string(const std::string& name)> screenshot;
};

// 一种请求的处理函数：读params，成功时把数据写进response并返回Ok，失败时用Fail(...)写{"error":...}并返回对应状态码。
using RequestHandler = RequestStatus(*)(const RequestContext& context, const JsonValue& params, JsonValue& response);

// 路由表的登记入口：各域的*_requests.cpp各提供一个Register函数，在里面一行一种请求。type必须是字符串常量(静态存储，
// 表里直接存它的string_view)，两个词，同一个资源查和改同名。重复登记同一个(方法, type)直接抛异常(开发期错误)。
class RequestRoutes {
public:
	virtual ~RequestRoutes() = default;
	virtual void Get(const char* type, RequestHandler handler) = 0;
	virtual void Post(const char* type, RequestHandler handler) = 0;
};

// 各域的登记函数(定义在各自的*_requests.cpp，见request_implement.md)。
void RegisterConfigRequests(RequestRoutes& routes);
void RegisterMapRequests(RequestRoutes& routes);
void RegisterPopulaceRequests(RequestRoutes& routes);
void RegisterIndustryRequests(RequestRoutes& routes);
void RegisterPlayerRequests(RequestRoutes& routes);

// 处理函数共用的小工具。
RequestStatus Fail(JsonValue& response, RequestStatus status, const std::string& error);

// 要求某个域存在，否则返回503。用法：REQUIRE_DOMAIN(context.player, "player", response);
#define REQUIRE_DOMAIN(pointer, name, response) \
	do { if (!(pointer)) return Fail((response), RequestStatus::Unavailable, std::string("no ") + (name) + " available"); } while (0)

// RequestHandle的Core实现：方法+type查两张哈希表(Get一张、Post一张，进程内只建一次)，一次就找到处理函数。
// 本方法的表里没有、另一张表里有返回405，两张都没有返回404。设计见request_implement.md。
class RequestImplement : public RequestHandle {
public:
	RequestImplement(Map* map, Populace* populace, Society* society, Story* story,
		Industry* industry, Traffic* traffic, Player* player);

	using RequestHandle::Get;
	using RequestHandle::Post;
	virtual RequestStatus Get(const char* type, const JsonValue& params) override;
	virtual RequestStatus Post(const char* type, const JsonValue& params) override;
	virtual const JsonValue& GetResponse() const override { return response; }

	using ScreenshotHandler = std::function<std::string(const std::string& name)>;
	void SetScreenshotHandler(ScreenshotHandler handler) { context.screenshot = std::move(handler); }

	// 路由表里登记过的全部请求类型(测试用：检查命名规则、覆盖面)。
	static std::vector<std::string> GetTypes();
	static std::vector<std::string> PostTypes();

private:
	RequestStatus Dispatch(bool isPost, const char* type, const JsonValue& params);

	RequestContext context;
	JsonValue response;
};
