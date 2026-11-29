#pragma once

#include "player/app_mod.h"

#include <string>
#include <vector>


// 新手教程手机App：按场景分组的按键表和各系统简介，多页静态文字。只给新手教学用，见app_tutorial.md。
class TutorialApp : public AppMod {
public:
	FOREVER_MOD_GENERIC_UNIT_TEST("app")
	TutorialApp();

	static const char* GetId() { return "app_tutorial"; }
	virtual const char* GetType() const override { return "app_tutorial"; }
	virtual const char* GetName() override;
	virtual const char* GetDisplay() override { return "新手教程"; }

	virtual void Init(Canvas* canvas, RequestHandle* request) override;
	virtual void Loop(Canvas* canvas, int ms, RequestHandle* request) override;
	virtual void Back(Canvas* canvas, RequestHandle* request) override; // 详情->目录；已经在目录则不做任何事
	virtual void Refresh(Canvas* canvas, RequestHandle* request) override; // 停在离开前的页面

private:
	enum class Screen { List, Detail };

	struct Page {
		std::string title;
		std::string body;
	};

	void Render(Canvas* canvas);
	void RenderList(Canvas* canvas) const;
	void RenderDetail(Canvas* canvas);
	int HitRow(int y) const;
	// 按画布宽度把正文折成多行(按UTF-8字符切，遇'\n'强制换行)。
	static std::vector<std::string> WrapText(const Canvas* canvas, const std::string& text, int maxWidth);

	std::vector<Page> pages;
	Screen screen = Screen::List;
	int selection = 0;
	int scroll = 0;     // 详情页从第几行开始显示
	int maxScroll = 0;  // 上一次渲染算出的最大滚动行数
	int rowHeight = 0;

public:
	// 存档保存/恢复下面这个命名计数器(count)，见Source/Dependence/common/mod.md。
	virtual int GetInstanceCounter() const override { return count; }
	virtual void SetInstanceCounter(int value) override { count = value; }
private:
	static int count;
	int id;
	std::string name;
};
