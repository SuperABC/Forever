# canvas.h / canvas.cpp

## 职责

`Canvas`：通用2D图形/输入画布(BGRA像素缓冲区+键鼠事件队列)，供小游戏(`PuzzleMod`)和手机App(`AppMod`)绘制与收取输入。接口覆盖范围参考SGL，命名和项目其它类保持PascalCase。

## 关键设计

- **不依赖UE头文件**，供`Basic.dll`这类运行时加载的Mod使用；但会用Windows GDI(`canvas.cpp`内部`#include <windows.h>`，只在`.cpp`的匿名namespace里出现，不污染头文件——`<windows.h>`的`min/max/TEXT`等宏会和UE头冲突)：字体渲染交给Windows自带字体库(默认微软雅黑，支持中英文+抗锯齿)，`SetFontSize`直接设置字体像素高度，`PutString`/`StringWidth`支持UTF-8和`\n`换行(GDI的`TextOut`不认换行，内部按行拆开)。`CreateCanvasFont`的参数组合(`FW_THIN`/`OUT_CHARACTER_PRECIS`/`CLIP_CHARACTER_PRECIS`等)是验证过能渲染正常粗细/字形的，换成看起来更"标准"的组合会导致字母粗细/字形不一致，不要改。只有一个固定默认字体，不做字体名/斜体/下划线切换，也不做SGL的文本字符网格模式。
- **网页(Emscripten)版**：`#ifdef __EMSCRIPTEN__`分支用浏览器2D canvas(`EM_JS`)画字，读回灰度当覆盖率混合，其余绘图共用同一套实现(`Tools/ModWeb`)。
- **跨模块堆分配约束**：`Canvas`常横跨UE模块(`UPuzzleWidget`注入按键)和`Basic.dll`(`PuzzleMod::Loop`消费)两侧使用，而它的方法是普通非virtual成员，`canvas.cpp`会被两侧各自编译、各自链接CRT/allocator。因此：
  - 键盘/鼠标事件队列用**定长环形队列`RingBuffer`**(纯POD，不涉及堆)，不用`std::deque`，否则一侧`push`分配的块被另一侧`pop`用自己的`operator delete`释放，会堆损坏。队列满了丢弃新事件。
  - `Bitmap`(`GetImage`/`PutImage`/`PutRawImage`)是`std::vector`：约定哪个模块创建的`Bitmap`就只由这个模块扩容/释放，不要让另一侧对同一个vector做修改。
  - 尺寸变化回调`ResizeFunc`是**裸函数指针+`void* userData`**，不用`std::function`，原因同上。
- **尺寸与会话复用**：`Init(w,h)`先调`ResetRuntime()`清掉旧所有者的 `ResizeFunc/userData`、键盘/鼠标事件队列、鼠标按键状态和滚轮累计，再分配缓冲区(不触发回调)。小游戏结束/取消/顶替时也先调`ResetRuntime()`，所以回调里的 `userData` 在 Puzzle 被销毁前一定已经注销，新一局不会带旧输入。宿主侦测到视口尺寸变化后调`Resize`重新分配(旧内容不保留，反正每帧整张重画)，并调当前注册的`ResizeFunc`通知PuzzleMod调整布局；尺寸没变直接跳过。同一时刻只支持一个回调。
- **宽线**：`PutLine(..., width)`按线宽算出矩形(两个填充三角形)，复用`PutTriangle`的扫描线填充；`width<=1`退化成1像素Bresenham。端点先取整，很短的线段会塌成一个点，多段拼接时拐角外侧有缝：连续折线(道路、路线)用下面的`PutPolyline`。
- **抗锯齿图元**(2026-12-13，移植自地图编辑器`Tools/MapEditor`的`rsFill`/`bandOf`，游戏内地图`UMapWidget`用)：浮点像素坐标，像素(x,y)覆盖[x,x+1)×[y,y+1)。
  - `FillPolygon(xy, count)`：非零环绕规则；每行4条子扫描线求交点、取填充区间，区间在每个像素里占的横向长度/4累加成覆盖率，按覆盖率×画笔alpha经`BlendPixel`混合。凹多边形、自交都行。
  - `PutPolyline(xy, count, lineWidth)`：去掉重合点后，沿折线两侧各偏半宽(拐角取两段法线的平均，斜接长度限在2倍半宽以内)拼成一个闭合多边形，一次`FillPolygon`，所以整条线连续无缝，很多极短的段也不会有洞。两端是平头。
  - `FillCircleAA(cx, cy, radius)`：按半径取12~64边的多边形填充。路段两端补它就是圆头，相邻两段首尾相接处不留缝。
  - 只加了非虚成员函数，没加数据成员(类布局不变)。CoreTest save套件`CheckCanvasPrimitives`查覆盖率、小段曲线无洞、拐角相接、圆。
- **不绘制开关**：`SetDrawEnabled(false)`后所有绘图调用(`Clear`/`Put*`/`FloodFill`/图片)直接返回，尺寸、`StringWidth`、`GetFontHeight`、输入照常，`PutString`仍返回高度——给在后台只跑逻辑的手机App用(`Core/player/phone.md`)，App的布局计算不受影响。`ClearScreen`总是清成黑色，要别的底色自己`PutRect`。
- **透明度**：`SetAlpha`(0~1)之后的所有绘图操作按这个比例和已有像素混合。
- **图片**：`Canvas::LoadImageFile(path, Bitmap&)`(static，不用任何画布状态，不需要Canvas实例)用stb_image(`common/3rdParty/stb_image.h`，公共领域，实现编进`canvas.cpp`)从磁盘解码，支持PNG/JPEG/BMP/GIF(只取第一帧)/TGA/PSD/HDR/PIC/PNM(不支持WebP/SVG)，Windows下路径按UTF-8解读，输出BGRA并保留alpha。`PutBitmap(bitmap,x,y,w,h)`双线性缩放+按图片每像素alpha(再乘`SetAlpha`)混合；`PutImage`(直接覆盖)和`PutRawImage`(忽略图片alpha)保持原样。`LoadImage`是Win32宏(`LoadImageW`)，所以方法名叫`LoadImageFile`。
- **mod图片资源约定**：图片放在`Resource/Mod/<mod名>/`下，**文件名按约定以`<puzzle id>_`开头**(如puzzle_dodge_bg.png；`Resource/Mod/Basic/puzzle_anykey_icon.png`；`<mod名>`只是目录名，不进文件名)。`LoadModImage`传完整文件名，`Config::GetResourceFilePath`按文件名在`config.json`的`resource_paths`里递归匹配、取第一个命中，代码不校验前缀，前缀只是靠约定保证全局唯一。mod用自由函数`LoadModImage(request, "puzzle_anykey_icon.png", bitmap)`加载(内部发Get "resource path"请求拿到路径，再直接调static的`Canvas::LoadImageFile`，不用临时造Canvas)。`Bitmap`由mod这一侧创建和释放，符合上面的跨模块堆约定。网页版(`Tools/ModWeb`)把`Resource/Mod/Basic`用`--embed-file`内嵌进html，其它mod的图片要加到`build_web.bat`里。
- **键盘**：宿主调`PushKey`注入，逻辑调`HasPendingKey`/`PopKey`/`ClearKeyBuffer`消费。常规字符键直接用ASCII值，没有ASCII字符的键用`KEY_CODE`常量(0x100以上，避免和ASCII重叠)；"抬起"事件在键码上按位或`KEY_RELEASED_FLAG`。
- **鼠标**：宿主调`SetMousePos`/`PushMouseButton`注入，逻辑读`MouseState`/`PopMouseEvent`。滚轮是一个累计整数(`PushMouseWheel`/`ConsumeMouseWheel`)，不进事件队列——滚轮没有按下/抬起，也不该让只认按键的小游戏看到多余事件。

## 依赖关系

- 依赖：标准库；`canvas.cpp`内部用Windows GDI。
- 被谁依赖：`puzzle_mod.h`/`app_mod.h`；`Source/Forever/UI/PuzzleWidget`/`PhoneWidget`持有并注入输入、把像素贴成纹理；`Core/player/puzzle.*`/`phone.*`。
