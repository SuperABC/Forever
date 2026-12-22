// 雨丝材质(M_WeatherRain)顶点阶段的 Custom 节点函数体：算每个四边形顶点的世界位置偏移。近处的单根雨丝和远处的雨幕共用，参数不同。
// 网格是 C++ 生成的一堆四边形：4 个顶点都放在同一个随机点上(这个点就是随机种子)，UV0=角(0/1)，UV1/UV2=另外 4 个随机数。
// 网格组件每帧被挪到相机位置；这里把每个粒子按"世界里固定的下落轨迹"回绕进以相机为中心的盒子里，所以相机怎么动雨都不跟着走。
//
// 输入：
//   LocalPos  顶点的本地坐标(= 随机种子点，范围 ±BoxSize/2)
//   UV0       这个顶点是四边形的哪个角：x 0左1右，y 0尾1头(头=下落方向)
//   Seed      4 个随机数(0~1)：x=出现的先后(雨越大显示得越多) y=下落速度档 z=长短 w=用哪一种雨丝
//   BoxSize   盒子边长(厘米)
//   Offset    累计下落位移/BoxSize，对 16 取模(C++每帧累加，风向变了也不跳)
//   CamMod    网格组件位置/BoxSize 的小数部分
//   Streak    xyz=雨丝半长向量(厘米，相对相机的运动方向×半长) w=半宽(厘米)
//   Fade      x,y=离相机这段距离内从 0 渐显到 1；z>0 时是远层：这个距离以内不画(留给近层)
//   Intensity 0~1，显示多少比例的粒子
//   OccRel    xy=网格组件位置-遮挡图中心 z=网格组件高度-拍遮挡图的相机高度
//   OccInfo   x=遮挡图边长(厘米) y=像素数 z=有没有内容 w=挡雨的范围往外扩多少(厘米)
//   Occ       遮挡图
//   VehCenter VehX VehY VehZ  玩家所在载具的包围盒(相对网格组件)：中心、三个轴/半长；VehCenter.w=0 表示没有
//   Atlas     x=贴图里横排几种 y=四边形半宽至少要几个像素(贴图里的线条越细这个数越大)
// 输出：return 顶点位置偏移；AlphaOut 这个粒子的不透明度系数；UVOut 贴图坐标

float3 seed = LocalPos / BoxSize + 0.5;
float speedK = 1.0 + floor(Seed.y * 8.0) / 16.0;      // 8 档速度，1 ~ 1.44 倍(16 的倍数分之一：Offset 对 16 取模时不跳)
float3 q = seed + Offset.xyz * speedK - CamMod.xyz;
float3 rel = (frac(q) - 0.5) * BoxSize;                // 相对网格组件(相机)的位置

float3 axis = Streak.xyz * (0.7 + 0.6 * Seed.z);
float3 toCamera = -rel;                             // 网格组件每帧就放在相机位置
float dist = length(toCamera);
float3 viewDir = toCamera / max(dist, 1.0);
float3 side = cross(axis, viewDir);
float sideLength = length(side);
side = sideLength > 1.0e-4 ? side / sideLength : float3(1.0, 0.0, 0.0);
// 贴图里雨丝只占四边形中间约六分之一宽。远处的雨丝不到一个像素宽：把四边形撑到雨丝大约一个像素，按比例变淡，不闪
float pixel = dist * 2.0 * GetTanHalfFieldOfView().x * ResolvedView.ViewSizeAndInvSize.z;
float halfWidth = max(Streak.w, pixel * Atlas.y);
float alpha = Streak.w / halfWidth;

alpha *= saturate((Intensity - Seed.x) * 12.0);
alpha *= smoothstep(Fade.x, Fade.y, dist);
float edge = max(max(abs(rel.x), abs(rel.y)), abs(rel.z)) / (BoxSize * 0.5);
alpha *= 1.0 - smoothstep(0.80, 1.0, edge);            // 盒子边上渐隐，回绕时不突然冒出来
if (Fade.z > 0.0) alpha *= smoothstep(Fade.z * 0.6, Fade.z, dist);

// 头上有东西遮着(低于遮挡图记的顶面)就不画；跨着顶面的雨丝/雨幕在顶面处截断(顶点沿雨丝方向收到顶面上，贴图坐标跟着收)，
// 否则一片几米长的雨幕中心在屋顶上面、下半截会从天花板里伸进屋。
float along = UV0.y * 2.0 - 1.0;                       // -1=尾(上) +1=头(下)
float2 ouv = (rel.xy + OccRel.xy) / OccInfo.x + 0.5;
if (OccInfo.z > 0.5 && all(abs(ouv - 0.5) < 0.495))
{
	float depth = Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv, 0).r;
	// 挡雨的范围往外扩一圈：前后左右各多查一个点，取最高的那个顶面，再加上雨丝下端(有风时斜出去的那头)。
	// 屋檐、墙根、门窗洞外面这一圈都不下：贴着墙的雨丝不会斜着伸进门窗，遮挡图一个像素(10厘米)的误差也不会让雨落到墙里面。
	float margin = OccInfo.w / OccInfo.x;
	float2 tipUV = axis.xy / OccInfo.x;
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + float2(margin, 0.0), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - float2(margin, 0.0), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + float2(0.0, margin), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - float2(0.0, margin), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + tipUV, 0).r);
	if (Fade.z > 0.0)
	{
		// 远层的一片雨幕有两米多宽：左右两边各多查一个点。只查中心的话，中心在街上的雨幕会有半边伸进旁边的楼里。
		float2 sideUV = side.xy * (halfWidth + OccInfo.w) / OccInfo.x;
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + sideUV, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - sideUV, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + sideUV * 0.5, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - sideUV * 0.5, 0).r);
	}
	float above = rel.z + OccRel.z + depth;            // 粒子中心高出顶面多少
	alpha *= saturate(above / 25.0);
	// 有风时雨丝是斜的，四边形的宽度方向也跟着歪：下边的两个角一高一低，低的那个角比中线低 |side.z|×半宽
	// (远层的雨幕半宽一米多，能低出半米)。按低的那个角截断，不然它会从薄屋顶的天花板里露出来。
	float dip = abs(side.z) * halfWidth;
	if (axis.z < -1.0e-3) along = min(along, (above - 2.0 - dip) / -axis.z);
	if (along < -1.0) alpha = 0.0;                     // 整个都在顶面以下
}
// 玩家坐着的车里不下雨
float3 vehicleDelta = rel - VehCenter.xyz;
if (VehCenter.w > 0.5 && abs(dot(vehicleDelta, VehX.xyz)) < 1.0 && abs(dot(vehicleDelta, VehY.xyz)) < 1.0 && abs(dot(vehicleDelta, VehZ.xyz)) < 1.0) alpha = 0.0;

float3 outPos = rel;
if (alpha > 0.002) outPos += axis * along + side * ((UV0.x * 2.0 - 1.0) * halfWidth);
AlphaOut = alpha;
UVOut = float2((floor(Seed.w * Atlas.x * 0.999) + UV0.x) / Atlas.x, along * 0.5 + 0.5);
return outPos - LocalPos;
