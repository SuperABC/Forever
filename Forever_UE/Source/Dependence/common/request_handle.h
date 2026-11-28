#pragma once

#include "json.h"


// 请求的结果状态，借鉴HTTP状态码(数值也一样，日志里一眼能认出来)，见request_handle.md。
enum class RequestStatus : int {
	Ok = 200,               // 成功，响应体是数据
	BadRequest = 400,       // 参数缺失/类型不对、值不合法(比如time_flow_ratio<=0)
	NotFound = 404,         // 没有这种请求类型，或者要找的东西不存在(没有这个市民、这条音轨、这个设置)
	MethodNotAllowed = 405, // 这种类型只能Get却用了Post，或者反过来
	Conflict = 409,         // 当前状态不允许(比如短信已经回复过)
	Unavailable = 503,      // 需要的域还没建好(没有player/map)、没有操控的市民
};

// 向Core发请求的句柄，定义在Dependence层供所有mod使用。借鉴HTTP：方法(Get/Post) + 请求类型(两个词，同一个资源查和改同名)
// + 参数对象 -> 状态码 + 响应体。全部请求类型见Core/common/request_implement.md。
class RequestHandle {
public:
	virtual ~RequestHandle() = default;

	// 查：不改任何状态(同HTTP GET)。type是两个词的请求类型(const char*，不跨DLL传std::string)，params是参数对象。
	virtual RequestStatus Get(const char* type, const JsonValue& params) = 0;

	// 改(同HTTP POST)。
	virtual RequestStatus Post(const char* type, const JsonValue& params) = 0;

	// 最近一次请求的响应体：成功时是数据，失败时是{"error": "原因"}。返回引用而不是按值返回，生命周期留在实现方
	// 那一侧，避免跨模块传值触发"由哪个模块的分配器释放"的问题，见request_handle.md。
	virtual const JsonValue& GetResponse() const = 0;

	// 不带参数的便捷写法：在调用方这一侧构造一个空参数对象。实现类要写 using RequestHandle::Get/Post，否则会被覆盖版本遮住。
	RequestStatus Get(const char* type) { return Get(type, JsonValue(DATA_OBJECT)); }
	RequestStatus Post(const char* type) { return Post(type, JsonValue(DATA_OBJECT)); }
};
