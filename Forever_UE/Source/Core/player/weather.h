#pragma once

#include <string>

class Time;

// 全局天气状态，由Player持有(和游戏时钟同域)。只管"现在是什么天气、多大"和"什么时候自动换"，
// 表现(云/雨雪/光照)全在UE层的UForeverWeatherFrameworkComponent。风是另一个独立的状态，见wind.h。详见weather.md。
class Weather {
	// 存档：PlayerSaveCodec直接读写私有字段(player.md)。
	friend class PlayerSaveCodec;
public:
	enum class Type {
		Cloudy,
		Rain,
		Snow,
	};

	Weather();

	// 天气名 <-> 枚举。名字是脚本/事件里用的字符串：cloudy/rain/snow。FromName认不出返回false且不改out。
	static const char* ToName(Type type);
	static bool FromName(const std::string& name, Type& out);

	Type GetType() const { return type; }
	const char* GetName() const { return ToName(type); }

	// 强度(0~1)：
	//   cloudy 是云量：0=晴空，0.5=云刚好铺满整个天空，再往上云更厚、天更暗；
	//   rain/snow 是雨雪的大小，同时自带 0.5+0.5×强度 的云量。
	float GetIntensity() const { return intensity; }
	// 云量(0~1)：cloudy就是强度，rain/snow是0.5+0.5×强度。
	float GetCloudiness() const;

	// 推进自动换天气的倒计时，到点就随机换一次天气并重抽下一次的间隔。
	// @deltaMs: 本次推进的游戏毫秒数
	// @currentTime: 当前游戏时间(算太阳高度决定温带当前是不是下雪季节)
	// @latitudeDegrees: 纬度(北正南负)；热带永不下雪，极圈内永远下雪，温带按太阳高度分季节
	void Tick(long long deltaMs, const Time& currentTime, double latitudeDegrees);

	// 脚本强制换天气(change_weather)：名字合法才生效，强度夹到0~1，同时重置自动换天气的倒计时(重新抽一个间隔)。
	// 和当前完全相同也算一次"换"(倒计时照样重置，但不标记变化)。名字不合法返回false。
	bool Set(const std::string& name, float newIntensity);

	// 自上次取走之后天气(类型或强度)变过就返回true并清标记。UE层每帧调用，据此广播weather_change事件。
	bool ConsumeChanged();

	// 每变一次加一。Player靠它发现"天气变了"，马上重抽一次风力(wind.h)；和ConsumeChanged的标记互不影响。
	unsigned GetRevision() const { return revision; }

private:
	// 按当前时间和纬度随机抽一个天气和强度，写进outType/outIntensity。
	static void PickRandom(const Time& currentTime, double latitudeDegrees, Type& outType, float& outIntensity);
	// 下一次自动换天气的间隔(游戏毫秒)：均值1天、标准差6小时的正态分布，下限2个游戏小时。
	static long long DrawIntervalMs();
	// 类型或强度和现在不一样才算变。
	void Apply(Type newType, float newIntensity);

	Type type = Type::Cloudy;
	float intensity = 0.f;
	// 距下一次自动换天气还剩多少游戏毫秒
	long long remainingMs = 0;
	bool changed = false;
	unsigned revision = 0;
};
