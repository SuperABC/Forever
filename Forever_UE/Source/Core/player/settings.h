#pragma once

#include "common/utility.h"

#include <cstdint>
#include <map>
#include <string>


class JsonValue;

// 全局设置字典：任意"键 -> 值"(值是ValueType：int/double/bool/string)，由Player持有、随world.player段存档。详见settings.md。
// 写入口：主线脚本顶层global_settings(开局)、global_setting Change(运行时)、Post "global setting"请求(mod/app)。
// 读入口：代码按名字Get*、脚本$$system.setting.<键>(UE层每帧同步)、Get "global setting"请求。
// Core自己认的键在kKnownKeys里登记了校验规则(比如time_flow_ratio必须是正数)，其余键原样存，由用到它的mod/脚本自己解释。
class GlobalSettings {
public:
	// 时钟流速：1.0=1真实秒1游戏分钟，默认10.0。Player::Tick读它。
	static constexpr const char* kTimeFlowRatio = "time_flow_ratio";
	// 纬度(度)：北极90到南极-90，默认30(北纬30度)。UE的天空组件按它和游戏日期算日月星的真实轨迹(日出日落随纬度和季节变)，每帧读。
	static constexpr const char* kLatitude = "latitude";

	GlobalSettings(); // 填入Core自己认的键的默认值

	// 写一个设置。返回空串=成功，否则是失败原因(键为空、Core认的键值不合法)，失败时不改任何东西。
	// Core认的数值键会统一存成double(脚本写"1"得到int也照收)。值没变不算变更。
	std::string Set(const std::string& key, const ValueType& value);

	// 没有这个键返回nullptr。
	const ValueType* Find(const std::string& key) const;
	double GetDouble(const std::string& key, double fallback) const;
	int GetInt(const std::string& key, int fallback) const;
	bool GetBool(const std::string& key, bool fallback) const;
	std::string GetString(const std::string& key, const std::string& fallback) const;

	const std::map<std::string, ValueType>& GetAll() const { return values; }

	// 变更计数：每次真的改了值加1，不存档。UE层据此决定要不要把字典重新写进system.setting.*。
	uint64_t ChangeCount() const { return changeCount; }

	// JSON标量(bool/整数/小数/字符串)转成ValueType，对象/数组/null返回false。脚本global_settings和post共用。
	static bool FromJson(const JsonValue& json, ValueType& out);

private:
	friend class PlayerSaveCodec;
	std::map<std::string, ValueType> values;
	uint64_t changeCount = 0;
};
