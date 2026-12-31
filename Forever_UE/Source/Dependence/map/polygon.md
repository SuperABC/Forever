# polygon.h / polygon.cpp

## 职责

2D多边形小工具，`GreenMod`基类和`Core/map/green.cpp`共用(原来这类函数散落在map.cpp/pier.cpp的匿名命名空间里，没法跨文件/跨DLL共用)。多边形用扁平数组`xy={x0,y0,x1,y1,...}`，首尾不重复，隐含最后一点连回第一点。**凹多边形可用，输入不能自交。** 全部是纯函数，只读入参，不碰全局状态，所以Core和mod各自编进自己的DLL也没有跨DLL问题。

## 关键设计

- **绕向约定**：`PolygonSignedArea`(shoelace)>0 表示"规整后"的多边形，`EnsurePositiveArea`把负的翻转过来。Core读入路网绿化时先规整；"逆时针"只是让"边的哪一侧是内部"有确定定义，**不要求凸**。
- **点在多边形内**：射线法，**边界上(1mm容差)算内**，所以贴边的圆心/装饰物不会被丢掉。
- **`SegmentInsidePolygon`**(圆心→接路点连线必须整条在多边形内)：线段与每条边求交点参数，把线段切成若干小段，**每段的中点**都要在多边形内；共线重叠的边取端点投影。凹角处的连线会被正确判出界。
- **`TriangulatePolygon`**(耳切，2026-12-21 加固)：`GreenMod::RandomPoint`做面积加权均匀采样、`Map::BuildGreenGround`铺绿化区地面都用它。
  - 先去掉重合点和共线点(夹角sin<1e-5，含折返尖刺)，剖分中切掉耳朵后只去掉真正共线的点(sin<1e-9；用宽松值会让剩下的部分和已切出的三角形有一条细缝重叠)。所以三角形个数可能少于n-2，但没有面积几乎为0的三角形。
  - 从上一次切掉的位置接着找耳朵；数值误差找不到耳朵时取被挡最少的凸角硬切，不会卡死。
  - 输出统一成有符号面积>0(和规整后的多边形同向)，输入绕向随意。
  - 测试：CoreTest `polygon` 套件(手写形状、几百个固定种子随机形状、编辑器在真实地图上填出来的多边形 `Tools/MapEditor/samples/fill_polygons.json`，顺逆时针各一遍：面积和、同向、重心在内、两两不重叠)。
- **`ClipConvexToRect`**：凸多边形和轴对齐矩形求交(Sutherland-Hodgman)，结果和输入同向、去掉了共线点(三角形顶点正好落在裁剪线上时会出现，按扇形拆会拆出面积为0的三角形)，空/面积≈0返回false。绿化区地面把三角形切到可建设格子上用。
- **`SignedDistanceToPolygon`**：内部为正的到边界距离，`GreenMod::FindLargestCircle`的单元格优先队列(polylabel式)用它：距离函数是1-Lipschitz，已有圆的"到圆边缘距离"取min后仍是1-Lipschitz，所以剪枝照样成立。

## 依赖关系

- 被谁依赖(补充)：`Core/map/map.cpp`的`BuildGreenGround`(剖分+裁剪)。

- 无外部依赖(只用`<vector>`/`<cmath>`)。
- 被谁依赖：`green_mod.cpp`(FindLargestCircle/RandomPoint)、`Core/map/green.cpp`(圆/装饰物过滤)、`Core/map/map.cpp`(InitGreens、LocateGreen)。
