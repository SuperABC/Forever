#pragma once

// 全局风力，由Player持有(和天气同域)。只管"现在风多大"和"什么时候自动变"，表现(树的摆动、雨雪斜着飘、风声)全在UE层的
// UForeverWeatherFrameworkComponent。和天气各走各的倒计时，但天气一变就马上跟着重抽一次。详见wind.md。
class Wind {
	// 存档：PlayerSaveCodec直接读写私有字段(player.md)。
	friend class PlayerSaveCodec;
public:
	Wind();

	// 风力(0~1)：0=没风，0.15上下是微风，0.5上下是中等的风，1=狂风。
	float GetIntensity() const { return intensity; }

	// 推进自动变风的倒计时，到点就按当前天气的强度重抽一次风力，并重抽下一次的间隔。
	// @deltaMs: 本次推进的游戏毫秒数
	// @weatherIntensity: 当前天气的强度(Weather::GetIntensity，不分cloudy/rain/snow)
	void Tick(long long deltaMs, float weatherIntensity);

	// 天气变了：马上按新天气的强度重抽一次风力，倒计时也重抽。
	void Refresh(float weatherIntensity);

	// 脚本直接设风力(change_wind)：夹到0~1，同时重置自动变风的倒计时。
	void Set(float newIntensity);

private:
	// 按天气强度抽一个风力：均值从天气强度0时的微风到强度1时的中等风，标准差从小到大(天气越恶劣风越没准)。
	static float Draw(float weatherIntensity);
	// 下一次自动变风的间隔(游戏毫秒)：均值1天、标准差6小时的正态分布(比天气快一倍)，下限1.5个游戏小时。
	static long long DrawIntervalMs();

	float intensity = 0.15f;
	// 距下一次自动变风还剩多少游戏毫秒
	long long remainingMs = 0;
};
