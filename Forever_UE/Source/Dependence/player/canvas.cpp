#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#define NOMINMAX
#include <windows.h>

#pragma comment(lib, "gdi32.lib")
#endif

#include "common/handle.h"
#include "json.h"

// 图片解码：stb_image(公共领域单头文件)，整个实现编进这个.cpp。Windows下让它按UTF-8解读路径。
#ifdef _WIN32
#define STBI_WINDOWS_UTF8
#endif
#define STB_IMAGE_IMPLEMENTATION
#include "3rdParty/stb_image.h"


using namespace std;

namespace {
#ifndef __EMSCRIPTEN__
	// GDI字体渲染:内存DC+HFONT,黑底白字TextOutW,读回灰度当覆盖率混合。
	// CreateCanvasFont的参数组合(FW_THIN/OUT_CHARACTER_PRECIS/CLIP_CHARACTER_PRECIS等)是验证过能渲染正常粗细/字形的,不要改。
	// 这些辅助函数封在匿名namespace里,不做成成员:HDC/HFONT不能出现在canvas.h(会把<windows.h>的宏带给所有包含者)。
	const wchar_t* kDefaultFontName = L"Microsoft YaHei"; // 中英文都覆盖

	HFONT CreateCanvasFont(int pixelHeight) {
		return CreateFontW(max(1, pixelHeight), 0, 0, 0, FW_THIN, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_CHARACTER_PRECIS, CLIP_CHARACTER_PRECIS,
			DEFAULT_QUALITY, FF_MODERN, kDefaultFontName);
	}

	wstring Utf8ToWide(const string& text) {
		if (text.empty()) return wstring();
		int wlen = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
		if (wlen <= 1) return wstring();
		wstring result(static_cast<size_t>(wlen) - 1, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), wlen);
		return result;
	}

	int MeasureLineHeight(int pixelHeight) {
		HDC screenDC = GetDC(nullptr);
		HDC memDC = CreateCompatibleDC(screenDC);
		HFONT font = CreateCanvasFont(pixelHeight);
		HFONT oldFont = static_cast<HFONT>(SelectObject(memDC, font));

		TEXTMETRICW metrics;
		GetTextMetricsW(memDC, &metrics);
		int lineHeight = metrics.tmHeight + metrics.tmExternalLeading;

		SelectObject(memDC, oldFont);
		DeleteObject(font);
		DeleteDC(memDC);
		ReleaseDC(nullptr, screenDC);
		return lineHeight > 0 ? lineHeight : pixelHeight;
	}

	int MeasureLineWidth(const wstring& wline, int pixelHeight) {
		if (wline.empty()) return 0;

		HDC screenDC = GetDC(nullptr);
		HDC memDC = CreateCompatibleDC(screenDC);
		HFONT font = CreateCanvasFont(pixelHeight);
		HFONT oldFont = static_cast<HFONT>(SelectObject(memDC, font));

		SIZE sz;
		GetTextExtentPoint32W(memDC, wline.c_str(), static_cast<int>(wline.size()), &sz);

		SelectObject(memDC, oldFont);
		DeleteObject(font);
		DeleteDC(memDC);
		ReleaseDC(nullptr, screenDC);
		return sz.cx;
	}

	// 画一行文字(不含'\n'):黑底白字渲染到内存位图,灰度当覆盖率,按画笔颜色/alpha混合(同BlendPixel算法,内联展开)。
	void DrawLine(vector<uint8_t>& buffer, int canvasWidth, int canvasHeight,
		const wstring& wline, int x, int y, int pixelHeight,
		uint8_t brushR, uint8_t brushG, uint8_t brushB, float brushAlpha) {
		if (wline.empty()) return;

		HDC screenDC = GetDC(nullptr);
		HDC memDC = CreateCompatibleDC(screenDC);
		HFONT font = CreateCanvasFont(pixelHeight);
		HFONT oldFont = static_cast<HFONT>(SelectObject(memDC, font));

		SIZE sz;
		GetTextExtentPoint32W(memDC, wline.c_str(), static_cast<int>(wline.size()), &sz);
		if (sz.cx <= 0 || sz.cy <= 0) {
			SelectObject(memDC, oldFont);
			DeleteObject(font);
			DeleteDC(memDC);
			ReleaseDC(nullptr, screenDC);
			return;
		}

		BITMAPINFOHEADER bi = {};
		bi.biSize = sizeof(BITMAPINFOHEADER);
		bi.biWidth = sz.cx;
		bi.biHeight = sz.cy; // 正数=自底向上存储(GDI默认)，下面读回时按这个顺序翻转
		bi.biPlanes = 1;
		bi.biBitCount = 24;
		bi.biCompression = BI_RGB;

		HBITMAP bitmap = CreateCompatibleBitmap(screenDC, sz.cx, sz.cy);
		HBITMAP oldBitmap = static_cast<HBITMAP>(SelectObject(memDC, bitmap));

		RECT rc = { 0, 0, sz.cx, sz.cy };
		FillRect(memDC, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
		SetTextColor(memDC, RGB(255, 255, 255));
		SetBkMode(memDC, TRANSPARENT);
		TextOutW(memDC, 0, 0, wline.c_str(), static_cast<int>(wline.size()));

		int rowStride = (sz.cx * 3 + 3) & ~3; // DIB每行按4字节对齐
		vector<uint8_t> bits(static_cast<size_t>(rowStride) * sz.cy);
		GetDIBits(memDC, bitmap, 0, sz.cy, bits.data(), reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS);

		for (int row = 0; row < sz.cy; row++) {
			int srcRow = sz.cy - 1 - row; // DIB自底向上存储，第0行对应位图最下面一行
			for (int col = 0; col < sz.cx; col++) {
				uint8_t gray = bits[static_cast<size_t>(srcRow) * rowStride + col * 3];
				if (!gray) continue;

				int px = x + col, py = y + row;
				if (px < 0 || px >= canvasWidth || py < 0 || py >= canvasHeight) continue;

				float alpha = (gray / 255.f) * brushAlpha;
				size_t idx = (static_cast<size_t>(py) * canvasWidth + px) * 4;
				buffer[idx + 0] = static_cast<uint8_t>(buffer[idx + 0] * (1.f - alpha) + brushB * alpha);
				buffer[idx + 1] = static_cast<uint8_t>(buffer[idx + 1] * (1.f - alpha) + brushG * alpha);
				buffer[idx + 2] = static_cast<uint8_t>(buffer[idx + 2] * (1.f - alpha) + brushR * alpha);
				buffer[idx + 3] = 255;
			}
		}

		SelectObject(memDC, oldBitmap);
		SelectObject(memDC, oldFont);
		DeleteObject(bitmap);
		DeleteObject(font);
		DeleteDC(memDC);
		ReleaseDC(nullptr, screenDC);
	}
#else
	// 网页(Emscripten)版文字:浏览器2D canvas画字,读回灰度当覆盖率混合;wchar_t在Emscripten上是32位。
	EM_JS(int, web_measure_width, (const wchar_t* text, int px), {
		if (!Module.__tc) { Module.__tc = document.createElement('canvas').getContext('2d'); }
		Module.__tc.font = px + 'px "Microsoft YaHei","PingFang SC","Noto Sans CJK SC","Noto Sans SC",sans-serif';
		return Math.ceil(Module.__tc.measureText(UTF32ToString(text)).width);
	});

	EM_JS(void, web_render_line, (const wchar_t* text, int px, unsigned char* out, int w, int h), {
		if (!Module.__tc) { Module.__tc = document.createElement('canvas').getContext('2d'); }
		var c = Module.__tc.canvas;
		c.width = w; c.height = h;
		var ctx = Module.__tc;
		ctx.fillStyle = '#000'; ctx.fillRect(0, 0, w, h);
		ctx.font = px + 'px "Microsoft YaHei","PingFang SC","Noto Sans CJK SC","Noto Sans SC",sans-serif';
		ctx.textBaseline = 'top';
		ctx.fillStyle = '#fff';
		ctx.fillText(UTF32ToString(text), 0, Math.round(px * 0.12));
		var data = ctx.getImageData(0, 0, w, h).data;
		for (var i = 0, n = w * h; i < n; i++) HEAPU8[out + i] = data[i * 4];
	});

	wstring Utf8ToWide(const string& text) {
		wstring result;
		size_t i = 0;
		while (i < text.size()) {
			unsigned char c = text[i];
			uint32_t cp = c;
			int extra = 0;
			if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
			else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
			else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
			i++;
			for (int k = 0; k < extra && i < text.size(); k++, i++) cp = (cp << 6) | (static_cast<unsigned char>(text[i]) & 0x3F);
			result.push_back(static_cast<wchar_t>(cp));
		}
		return result;
	}

	int MeasureLineHeight(int pixelHeight) {
		return max(1, static_cast<int>(pixelHeight * 1.32f + 0.5f)); // 接近微软雅黑在GDI里的行高
	}

	int MeasureLineWidth(const wstring& wline, int pixelHeight) {
		if (wline.empty()) return 0;
		return web_measure_width(wline.c_str(), max(1, pixelHeight));
	}

	void DrawLine(vector<uint8_t>& buffer, int canvasWidth, int canvasHeight,
		const wstring& wline, int x, int y, int pixelHeight,
		uint8_t brushR, uint8_t brushG, uint8_t brushB, float brushAlpha) {
		if (wline.empty()) return;

		int w = MeasureLineWidth(wline, pixelHeight);
		int h = MeasureLineHeight(pixelHeight);
		if (w <= 0 || h <= 0) return;

		vector<uint8_t> gray(static_cast<size_t>(w) * h);
		web_render_line(wline.c_str(), max(1, pixelHeight), gray.data(), w, h);

		for (int row = 0; row < h; row++) {
			for (int col = 0; col < w; col++) {
				uint8_t g = gray[static_cast<size_t>(row) * w + col];
				if (!g) continue;

				int px = x + col, py = y + row;
				if (px < 0 || px >= canvasWidth || py < 0 || py >= canvasHeight) continue;

				float alpha = (g / 255.f) * brushAlpha;
				size_t idx = (static_cast<size_t>(py) * canvasWidth + px) * 4;
				buffer[idx + 0] = static_cast<uint8_t>(buffer[idx + 0] * (1.f - alpha) + brushB * alpha);
				buffer[idx + 1] = static_cast<uint8_t>(buffer[idx + 1] * (1.f - alpha) + brushG * alpha);
				buffer[idx + 2] = static_cast<uint8_t>(buffer[idx + 2] * (1.f - alpha) + brushR * alpha);
				buffer[idx + 3] = 255;
			}
		}
	}
#endif
}

Canvas::Canvas() {

}

void Canvas::Init(int inWidth, int inHeight) {
	ResetRuntime();
	width = inWidth;
	height = inHeight;
	AllocateBuffer();
}

void Canvas::ResetRuntime() {
	keyQueue.Clear();
	mouseQueue.Clear();
	mouseState = MouseState();
	wheelDelta = 0;
	resizeFunc = nullptr;
	resizeUserData = nullptr;
}

void Canvas::Resize(int inWidth, int inHeight) {
	if (inWidth == width && inHeight == height) return;
	width = inWidth;
	height = inHeight;
	AllocateBuffer();
	if (resizeFunc) resizeFunc(resizeUserData, width, height);
}

void CanvasInit(Canvas& canvas, int width, int height) { canvas.Init(width, height); }
void CanvasResetRuntime(Canvas& canvas) { canvas.ResetRuntime(); }
void CanvasResize(Canvas& canvas, int width, int height) { canvas.Resize(width, height); }

void Canvas::SetResizeFunc(ResizeFunc func, void* userData) {
	resizeFunc = func;
	resizeUserData = userData;
}

void Canvas::AllocateBuffer() {
	buffer.assign(static_cast<size_t>(width) * height * 4, 0);
	for (size_t i = 3; i < buffer.size(); i += 4) buffer[i] = 255; // A通道恒为不透明
}

int Canvas::GetWidth() const { return width; }
int Canvas::GetHeight() const { return height; }
const uint8_t* Canvas::GetData() const { return buffer.data(); }
int Canvas::GetDataSize() const { return static_cast<int>(buffer.size()); }

void Canvas::SetColor(int r, int g, int b) {
	brushR = static_cast<uint8_t>(clamp(r, 0, 255));
	brushG = static_cast<uint8_t>(clamp(g, 0, 255));
	brushB = static_cast<uint8_t>(clamp(b, 0, 255));
}

void Canvas::SetAlpha(float alpha) { brushAlpha = clamp(alpha, 0.f, 1.f); }
float Canvas::GetAlpha() const { return brushAlpha; }

void Canvas::ClearScreen() {
	if (!drawEnabled) return; // 后台运行的app：不画
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			size_t idx = (static_cast<size_t>(y) * width + x) * 4;
			buffer[idx + 0] = 0; buffer[idx + 1] = 0; buffer[idx + 2] = 0; buffer[idx + 3] = 255;
		}
	}
}

bool Canvas::InBounds(int x, int y) const {
	return x >= 0 && y >= 0 && x < width && y < height;
}

void Canvas::BlendPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, float alpha) {
	if (!InBounds(x, y)) return;
	size_t idx = (static_cast<size_t>(y) * width + x) * 4;
	if (alpha >= 1.f) {
		buffer[idx + 0] = b; buffer[idx + 1] = g; buffer[idx + 2] = r; buffer[idx + 3] = 255;
		return;
	}
	buffer[idx + 0] = static_cast<uint8_t>(buffer[idx + 0] * (1.f - alpha) + b * alpha);
	buffer[idx + 1] = static_cast<uint8_t>(buffer[idx + 1] * (1.f - alpha) + g * alpha);
	buffer[idx + 2] = static_cast<uint8_t>(buffer[idx + 2] * (1.f - alpha) + r * alpha);
	buffer[idx + 3] = 255;
}

void Canvas::PutPixel(int x, int y) {
	if (!drawEnabled) return; // 后台运行的app：不画
	BlendPixel(x, y, brushR, brushG, brushB, brushAlpha);
}

Color Canvas::GetPixel(int x, int y) const {
	Color result;
	if (!InBounds(x, y)) return result;
	size_t idx = (static_cast<size_t>(y) * width + x) * 4;
	result.b = buffer[idx + 0]; result.g = buffer[idx + 1]; result.r = buffer[idx + 2]; result.a = buffer[idx + 3];
	return result;
}

void Canvas::PutLine(int x1, int y1, int x2, int y2) {
	if (!drawEnabled) return; // 后台运行的app：不画
	// Bresenham直线算法
	int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
	int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
	int err = dx + dy;
	int x = x1, y = y1;
	while (true) {
		PutPixel(x, y);
		if (x == x2 && y == y2) break;
		int e2 = 2 * err;
		if (e2 >= dy) { err += dy; x += sx; }
		if (e2 <= dx) { err += dx; y += sy; }
	}
}

void Canvas::PutLine(int x1, int y1, int x2, int y2, int width) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (width <= 1) {
		PutLine(x1, y1, x2, y2);
		return;
	}

	// 沿线段垂直方向往两侧各偏移半个线宽得4个角点,拆成2个填充三角形(复用PutTriangle)。
	float dx = static_cast<float>(x2 - x1), dy = static_cast<float>(y2 - y1);
	float len = sqrtf(dx * dx + dy * dy);
	float px = 0.f, py = 0.f;
	if (len > 0.0001f) {
		px = -dy / len;
		py = dx / len;
	}
	float halfWidth = width * 0.5f;

	int ax = static_cast<int>(lroundf(x1 + px * halfWidth));
	int ay = static_cast<int>(lroundf(y1 + py * halfWidth));
	int bx = static_cast<int>(lroundf(x2 + px * halfWidth));
	int by = static_cast<int>(lroundf(y2 + py * halfWidth));
	int cx = static_cast<int>(lroundf(x2 - px * halfWidth));
	int cy = static_cast<int>(lroundf(y2 - py * halfWidth));
	int ex = static_cast<int>(lroundf(x1 - px * halfWidth));
	int ey = static_cast<int>(lroundf(y1 - py * halfWidth));

	PutTriangle(ax, ay, bx, by, cx, cy, true);
	PutTriangle(ax, ay, cx, cy, ex, ey, true);
}

void Canvas::FastLine(int x1, int x2, int y) {
	if (x1 > x2) swap(x1, x2);
	for (int x = x1; x <= x2; x++) PutPixel(x, y);
}

void Canvas::PutRect(int x1, int y1, int x2, int y2, bool fill) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (x1 > x2) swap(x1, x2);
	if (y1 > y2) swap(y1, y2);
	if (fill) {
		for (int y = y1; y <= y2; y++) FastLine(x1, x2, y);
	}
	else {
		FastLine(x1, x2, y1);
		FastLine(x1, x2, y2);
		for (int y = y1; y <= y2; y++) { PutPixel(x1, y); PutPixel(x2, y); }
	}
}

namespace {
	// 三角形重心坐标测试——PutTriangle填充用，简单直接、不追求扫描线效率(画布小、调用少)。
	float EdgeFunction(int ax, int ay, int bx, int by, int px, int py) {
		return static_cast<float>((bx - ax) * (py - ay) - (by - ay) * (px - ax));
	}
}

void Canvas::FillPolygon(const float* xy, int count) {
	if (!drawEnabled || !xy || count < 3 || width <= 0 || height <= 0) return;
	float minY = xy[1], maxY = xy[1];
	for (int i = 1; i < count; i++) {
		minY = std::min(minY, xy[i * 2 + 1]);
		maxY = std::max(maxY, xy[i * 2 + 1]);
	}
	const int rowBegin = std::max(0, static_cast<int>(std::floor(minY)));
	const int rowEnd = std::min(height - 1, static_cast<int>(std::ceil(maxY)));
	if (rowBegin > rowEnd) return;

	// 每行4条子扫描线：求和边的交点，按非零环绕取填充区间，把区间在每个像素里占的横向长度/4累加成覆盖率。
	constexpr int kSub = 4;
	std::vector<float> coverage(static_cast<size_t>(width) + 1, 0.f);
	std::vector<std::pair<float, int>> crossings;
	for (int y = rowBegin; y <= rowEnd; y++) {
		float spanMin = 1e30f, spanMax = -1e30f;
		for (int s = 0; s < kSub; s++) {
			const float sy = y + (s + 0.5f) / kSub;
			crossings.clear();
			for (int i = 0; i < count; i++) {
				const float ax = xy[i * 2], ay = xy[i * 2 + 1];
				const int j = (i + 1) % count;
				const float bx = xy[j * 2], by = xy[j * 2 + 1];
				if ((ay <= sy) == (by <= sy)) continue;
				crossings.emplace_back(ax + (sy - ay) * (bx - ax) / (by - ay), by > ay ? 1 : -1);
			}
			if (crossings.size() < 2) continue;
			std::sort(crossings.begin(), crossings.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			int winding = 0;
			for (size_t i = 0; i + 1 < crossings.size(); i++) {
				winding += crossings[i].second;
				if (winding == 0) continue;
				const float xa = std::max(0.f, crossings[i].first);
				const float xb = std::min(static_cast<float>(width), crossings[i + 1].first);
				if (xb <= xa) continue;
				spanMin = std::min(spanMin, xa);
				spanMax = std::max(spanMax, xb);
				const int ia = static_cast<int>(std::floor(xa)), ib = static_cast<int>(std::floor(xb));
				if (ia == ib) {
					coverage[ia] += (xb - xa) / kSub;
				}
				else {
					coverage[ia] += (ia + 1 - xa) / kSub;
					for (int x = ia + 1; x < ib; x++) coverage[x] += 1.f / kSub;
					if (ib < width) coverage[ib] += (xb - ib) / kSub;
				}
			}
		}
		if (spanMin > spanMax) continue;
		const int xBegin = std::max(0, static_cast<int>(std::floor(spanMin)));
		const int xEnd = std::min(width - 1, static_cast<int>(std::ceil(spanMax)));
		for (int x = xBegin; x <= xEnd; x++) {
			const float c = coverage[x];
			coverage[x] = 0.f;
			if (c <= 0.f) continue;
			BlendPixel(x, y, brushR, brushG, brushB, std::min(1.f, c) * brushAlpha);
		}
		if (xEnd + 1 <= width) coverage[xEnd + 1] = 0.f;
	}
}

void Canvas::PutPolyline(const float* xy, int count, float lineWidth) {
	if (!drawEnabled || !xy || count < 2 || lineWidth <= 0.f) return;
	// 去掉重合点(长度为0的段没有法线)。
	std::vector<float> pts;
	pts.reserve(static_cast<size_t>(count) * 2);
	for (int i = 0; i < count; i++) {
		const float x = xy[i * 2], y = xy[i * 2 + 1];
		const size_t n = pts.size();
		if (n >= 2 && std::fabs(x - pts[n - 2]) < 1e-3f && std::fabs(y - pts[n - 1]) < 1e-3f) continue;
		pts.push_back(x);
		pts.push_back(y);
	}
	const int n = static_cast<int>(pts.size() / 2);
	if (n < 2) return;
	const float half = lineWidth * 0.5f;
	auto normalOf = [&](int a, int b, float& nx, float& ny) {
		const float dx = pts[b * 2] - pts[a * 2], dy = pts[b * 2 + 1] - pts[a * 2 + 1];
		const float len = std::sqrt(dx * dx + dy * dy);
		nx = len > 0.f ? -dy / len : 0.f;
		ny = len > 0.f ? dx / len : 0.f;
	};
	std::vector<float> band(static_cast<size_t>(n) * 4);
	for (int i = 0; i < n; i++) {
		float n0x, n0y, n1x, n1y;
		if (i > 0) normalOf(i - 1, i, n0x, n0y); else normalOf(0, 1, n0x, n0y);
		if (i + 1 < n) normalOf(i, i + 1, n1x, n1y); else { n1x = n0x; n1y = n0y; }
		float nx = n0x + n1x, ny = n0y + n1y;
		const float nl = std::sqrt(nx * nx + ny * ny);
		if (nl < 1e-6f) { nx = n0x; ny = n0y; } else { nx /= nl; ny /= nl; }
		// 斜接长度 = 半宽/cos(半个转角)，转角很尖时限制在2倍半宽，免得拉出长刺。
		const float k = half / std::max(0.5f, nx * n0x + ny * n0y);
		const float px = pts[i * 2], py = pts[i * 2 + 1];
		band[i * 2] = px + nx * k;                         // 左侧顺着走
		band[i * 2 + 1] = py + ny * k;
		band[(2 * n - 1 - i) * 2] = px - nx * k;           // 右侧倒着接上，拼成闭合多边形
		band[(2 * n - 1 - i) * 2 + 1] = py - ny * k;
	}
	FillPolygon(band.data(), n * 2);
}

void Canvas::FillCircleAA(float cx, float cy, float radius) {
	if (!drawEnabled || radius <= 0.f) return;
	const int segments = std::max(12, std::min(64, static_cast<int>(std::ceil(radius * 3.f))));
	std::vector<float> pts(static_cast<size_t>(segments) * 2);
	for (int i = 0; i < segments; i++) {
		const float a = 6.28318530718f * i / segments;
		pts[i * 2] = cx + std::cos(a) * radius;
		pts[i * 2 + 1] = cy + std::sin(a) * radius;
	}
	FillPolygon(pts.data(), segments);
}

void Canvas::PutTriangle(int x1, int y1, int x2, int y2, int x3, int y3, bool fill) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (!fill) {
		PutLine(x1, y1, x2, y2);
		PutLine(x2, y2, x3, y3);
		PutLine(x3, y3, x1, y1);
		return;
	}

	int minX = min({ x1, x2, x3 }), maxX = max({ x1, x2, x3 });
	int minY = min({ y1, y2, y3 }), maxY = max({ y1, y2, y3 });
	for (int y = minY; y <= maxY; y++) {
		for (int x = minX; x <= maxX; x++) {
			float w0 = EdgeFunction(x2, y2, x3, y3, x, y);
			float w1 = EdgeFunction(x3, y3, x1, y1, x, y);
			float w2 = EdgeFunction(x1, y1, x2, y2, x, y);
			bool hasNeg = (w0 < 0) || (w1 < 0) || (w2 < 0);
			bool hasPos = (w0 > 0) || (w1 > 0) || (w2 > 0);
			if (!(hasNeg && hasPos)) PutPixel(x, y);
		}
	}
}

void Canvas::PutCircle(int x, int y, int radius, bool fill) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (radius <= 0) return;
	for (int dy = -radius; dy <= radius; dy++) {
		for (int dx = -radius; dx <= radius; dx++) {
			float dist = sqrtf(static_cast<float>(dx * dx + dy * dy));
			if (fill) {
				if (dist <= radius + 0.5f) PutPixel(x + dx, y + dy);
			}
			else {
				if (fabsf(dist - radius) < 0.75f) PutPixel(x + dx, y + dy);
			}
		}
	}
}

void Canvas::PutEllipse(int x, int y, int radiusX, int radiusY, bool fill) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (radiusX <= 0 || radiusY <= 0) return;
	for (int dy = -radiusY; dy <= radiusY; dy++) {
		for (int dx = -radiusX; dx <= radiusX; dx++) {
			float value = (dx * dx) / static_cast<float>(radiusX * radiusX) + (dy * dy) / static_cast<float>(radiusY * radiusY);
			if (fill) {
				if (value <= 1.f) PutPixel(x + dx, y + dy);
			}
			else {
				if (fabsf(value - 1.f) < 0.08f) PutPixel(x + dx, y + dy);
			}
		}
	}
}

void Canvas::FloodFill(int x, int y, Color color) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (!InBounds(x, y)) return;
	Color target = GetPixel(x, y);
	if (target.r == color.r && target.g == color.g && target.b == color.b) return;

	vector<pair<int, int>> stack;
	stack.emplace_back(x, y);
	while (!stack.empty()) {
		auto [cx, cy] = stack.back();
		stack.pop_back();
		if (!InBounds(cx, cy)) continue;

		Color current = GetPixel(cx, cy);
		if (current.r != target.r || current.g != target.g || current.b != target.b) continue;

		size_t idx = (static_cast<size_t>(cy) * width + cx) * 4;
		buffer[idx + 0] = color.b; buffer[idx + 1] = color.g; buffer[idx + 2] = color.r; buffer[idx + 3] = 255;

		stack.emplace_back(cx + 1, cy);
		stack.emplace_back(cx - 1, cy);
		stack.emplace_back(cx, cy + 1);
		stack.emplace_back(cx, cy - 1);
	}
}

void Canvas::GetImage(int left, int top, int right, int bottom, Bitmap& outBitmap) const {
	if (left > right) swap(left, right);
	if (top > bottom) swap(top, bottom);
	outBitmap.width = right - left + 1;
	outBitmap.height = bottom - top + 1;
	outBitmap.data.assign(static_cast<size_t>(outBitmap.width) * outBitmap.height * 4, 0);

	for (int y = 0; y < outBitmap.height; y++) {
		for (int x = 0; x < outBitmap.width; x++) {
			size_t dstIdx = (static_cast<size_t>(y) * outBitmap.width + x) * 4;
			int srcX = left + x, srcY = top + y;
			if (!InBounds(srcX, srcY)) continue;
			size_t srcIdx = (static_cast<size_t>(srcY) * width + srcX) * 4;
			memcpy(&outBitmap.data[dstIdx], &buffer[srcIdx], 4);
		}
	}
}

void Canvas::PutImage(int left, int top, const Bitmap& bitmap) {
	if (!drawEnabled) return; // 后台运行的app：不画
	for (int y = 0; y < bitmap.height; y++) {
		for (int x = 0; x < bitmap.width; x++) {
			int dstX = left + x, dstY = top + y;
			if (!InBounds(dstX, dstY)) continue;
			size_t srcIdx = (static_cast<size_t>(y) * bitmap.width + x) * 4;
			size_t dstIdx = (static_cast<size_t>(dstY) * width + dstX) * 4;
			memcpy(&buffer[dstIdx], &bitmap.data[srcIdx], 4);
		}
	}
}

void Canvas::PutRawImage(const uint8_t* srcBGRA, int srcWidth, int srcHeight, int x, int y, int dstWidth, int dstHeight) {
	if (!drawEnabled) return; // 后台运行的app：不画
	if (!srcBGRA || srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) return;

	for (int dy = 0; dy < dstHeight; dy++) {
		for (int dx = 0; dx < dstWidth; dx++) {
			int srcX = dx * srcWidth / dstWidth;
			int srcY = dy * srcHeight / dstHeight;
			size_t srcIdx = (static_cast<size_t>(srcY) * srcWidth + srcX) * 4;
			BlendPixel(x + dx, y + dy, srcBGRA[srcIdx + 2], srcBGRA[srcIdx + 1], srcBGRA[srcIdx + 0], brushAlpha);
		}
	}
}

bool Canvas::LoadImageFile(const string& path, Bitmap& outBitmap) {
	int w = 0, h = 0, channels = 0;
	// path是UTF-8(资源文件名索引是UTF-8，见Core/common/config.md)；Windows下STBI_WINDOWS_UTF8让stbi按UTF-8打开。
	unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &channels, 4); // 强制4通道RGBA
	if (!pixels || w <= 0 || h <= 0) {
		if (pixels) stbi_image_free(pixels);
		return false;
	}

	Bitmap result;
	result.width = w;
	result.height = h;
	result.data.resize(static_cast<size_t>(w) * h * 4);
	for (size_t i = 0, n = static_cast<size_t>(w) * h; i < n; i++) {
		result.data[i * 4 + 0] = pixels[i * 4 + 2]; // B
		result.data[i * 4 + 1] = pixels[i * 4 + 1]; // G
		result.data[i * 4 + 2] = pixels[i * 4 + 0]; // R
		result.data[i * 4 + 3] = pixels[i * 4 + 3]; // A
	}
	stbi_image_free(pixels);
	outBitmap = std::move(result);
	return true;
}

void Canvas::PutBitmap(const Bitmap& bitmap, int x, int y, int dstWidth, int dstHeight) {
	if (!drawEnabled) return; // 后台运行的app：不画
	int srcW = bitmap.width, srcH = bitmap.height;
	if (srcW <= 0 || srcH <= 0 || bitmap.data.size() < static_cast<size_t>(srcW) * srcH * 4) return;
	if (dstWidth <= 0) dstWidth = srcW;
	if (dstHeight <= 0) dstHeight = srcH;

	// 只遍历和画布相交的目标像素。
	int x0 = max(0, -x), x1 = min(dstWidth, width - x);
	int y0 = max(0, -y), y1 = min(dstHeight, height - y);
	const uint8_t* src = bitmap.data.data();

	for (int dy = y0; dy < y1; dy++) {
		// 目标像素中心映射回源图坐标，做双线性采样。
		float fy = (dy + 0.5f) * srcH / dstHeight - 0.5f;
		int sy0 = clamp(static_cast<int>(floorf(fy)), 0, srcH - 1);
		int sy1 = min(sy0 + 1, srcH - 1);
		float ty = clamp(fy - sy0, 0.f, 1.f);

		for (int dx = x0; dx < x1; dx++) {
			float fx = (dx + 0.5f) * srcW / dstWidth - 0.5f;
			int sx0 = clamp(static_cast<int>(floorf(fx)), 0, srcW - 1);
			int sx1 = min(sx0 + 1, srcW - 1);
			float tx = clamp(fx - sx0, 0.f, 1.f);

			const uint8_t* p00 = src + (static_cast<size_t>(sy0) * srcW + sx0) * 4;
			const uint8_t* p10 = src + (static_cast<size_t>(sy0) * srcW + sx1) * 4;
			const uint8_t* p01 = src + (static_cast<size_t>(sy1) * srcW + sx0) * 4;
			const uint8_t* p11 = src + (static_cast<size_t>(sy1) * srcW + sx1) * 4;

			float c[4];
			for (int k = 0; k < 4; k++) {
				float top = p00[k] + (p10[k] - p00[k]) * tx;
				float bottom = p01[k] + (p11[k] - p01[k]) * tx;
				c[k] = top + (bottom - top) * ty;
			}
			float alpha = c[3] / 255.f * brushAlpha;
			if (alpha <= 0.f) continue;
			BlendPixel(x + dx, y + dy, static_cast<uint8_t>(c[2] + 0.5f), static_cast<uint8_t>(c[1] + 0.5f),
				static_cast<uint8_t>(c[0] + 0.5f), alpha);
		}
	}
}

void Canvas::SetFontSize(int size) {
	fontSize = max(1, size);
}

void Canvas::PutChar(char ch, int x, int y) {
	PutString(string(1, ch), x, y);
}

int Canvas::PutString(const string& text, int x, int y) {
	if (text.empty() || width <= 0 || height <= 0) return 0;

	int lineHeight = MeasureLineHeight(fontSize);
	int curY = y;
	size_t start = 0;
	for (size_t i = 0; i <= text.size(); i++) {
		if (i != text.size() && text[i] != '\n') continue;

		string line = text.substr(start, i - start);
		if (!line.empty() && drawEnabled) { // 不画时照样返回高度，布局计算不受影响
			wstring wline = Utf8ToWide(line);
			DrawLine(buffer, width, height, wline, x, curY, fontSize, brushR, brushG, brushB, brushAlpha);
		}
		curY += lineHeight;
		start = i + 1;
	}
	return curY - y;
}

int Canvas::StringWidth(const string& text) const {
	int maxWidth = 0;
	size_t start = 0;
	for (size_t i = 0; i <= text.size(); i++) {
		if (i != text.size() && text[i] != '\n') continue;

		wstring wline = Utf8ToWide(text.substr(start, i - start));
		maxWidth = max(maxWidth, MeasureLineWidth(wline, fontSize));
		start = i + 1;
	}
	return maxWidth;
}

int Canvas::GetFontHeight() const {
	return MeasureLineHeight(fontSize);
}

void Canvas::PushKey(int code) {
	keyQueue.Push(code);
}

bool Canvas::HasPendingKey() const {
	return !keyQueue.Empty();
}

int Canvas::PopKey() {
	return keyQueue.Pop();
}

void Canvas::ClearKeyBuffer() {
	keyQueue.Clear();
}

void Canvas::SetMousePos(int x, int y) {
	mouseState.x = x;
	mouseState.y = y;
}

void Canvas::PushMouseButton(int button, bool down) {
	if (button < 0 || button > 2) return;
	mouseState.buttons[button] = down;
	mouseQueue.Push({ mouseState.x, mouseState.y, button, down });
}

MouseState Canvas::GetMouseState() const {
	return mouseState;
}

bool Canvas::HasPendingMouseEvent() const {
	return !mouseQueue.Empty();
}

MouseEvent Canvas::PopMouseEvent() {
	return mouseQueue.Pop();
}

void Canvas::ClearMouseBuffer() {
	mouseQueue.Clear();
	wheelDelta = 0;
}

void Canvas::PushMouseWheel(int delta) {
	wheelDelta += delta;
}

int Canvas::ConsumeMouseWheel() {
	int delta = wheelDelta;
	wheelDelta = 0;
	return delta;
}

bool LoadModImage(RequestHandle* request, const string& fileName, Bitmap& outBitmap) {
	if (!request) return false;
	JsonValue params(DATA_OBJECT);
	params["name"] = fileName;
	if (request->Get("resource path", params) != RequestStatus::Ok) return false;
	return Canvas::LoadImageFile(request->GetResponse()["path"].AsString(), outBitmap);
}
