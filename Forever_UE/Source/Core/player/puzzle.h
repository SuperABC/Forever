#pragma once

#include "player/puzzle_mod.h"
#include "player/puzzle_factory.h"

#include <string>


// Puzzle：小游戏实体，薄包装类，持有Mod*+Factory*，方法直接转发——照抄
// Core/populace/scheduler.h那种"Citizen独占持有一个Scheduler"的写法（这里是
// UPuzzleWidget独占持有一个Puzzle，见Source/Forever/UI/PuzzleWidget.h）。
class Puzzle {
public:
	/*
	* 禁止默认构造
	*/
	Puzzle() = delete;

	/*
	* 构造小游戏实体
	* @factory: 小游戏工厂
	* @id: 小游戏类型标识
	*/
	Puzzle(PuzzleFactory* factory, const std::string& id);

	/*
	* 析构小游戏实体：factory->DestroyPuzzle(mod)
	*/
	~Puzzle();

	/*
	* 小游戏动态类型标识
	*/
	std::string GetType() const;

	/*
	* 小游戏实例唯一名称
	*/
	std::string GetName() const;

	/*
	* 设置剧情脚本传给小游戏的启动参数，需在Init之前调用
	* @param: 参数字符串，空串表示脚本没传
	*/
	void SetParam(const std::string& param);

	/*
	* 初始化小游戏
	* @canvas: 画布，不持有所有权
	* @request: 向Core发起查询的句柄
	*/
	void Init(Canvas* canvas, RequestHandle* request);

	/*
	* 每帧更新逻辑
	* @canvas: 画布，不持有所有权
	* @ms: 距上一帧的毫秒数
	* @request: 向Core发起查询的句柄
	* @return: nullptr继续运行；非空表示小游戏结束，指针是结果json(归mod实例所有，Puzzle销毁
	*   前有效，调用方只读，需要的话在销毁前拷走)
	*/
	JsonValue* Loop(Canvas* canvas, int ms, RequestHandle* request);

private:
	// 工厂
	PuzzleFactory* factory;

	// 模组对象
	PuzzleMod* mod;
};
