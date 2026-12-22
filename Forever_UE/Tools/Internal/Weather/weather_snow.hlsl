// 雪花材质(M_WeatherSnow)顶点阶段的 Custom 节点函数体。网格同雨丝。近处的单片雪花和远处的雪幕共用，参数不同。
//
// 输入(和雨丝同名的含义相同)：
//   LocalPos UV0 BoxSize Offset CamMod Intensity OccRel OccInfo Occ VehCenter VehX VehY VehZ Fade
//   Seed      x=摆动相位和用哪一种雪花 y=下落速度档 z=大小 w=朝向和自转
//   Time      天气时间(秒)
//   Shape     x=半径(厘米) y=飘动幅度(厘米) z=离相机这个距离以内虚化放大(厘米) w=1 时不自转不翻滚(远层的雪幕)
//   Atlas     x=贴图横排几种 y=竖排几种 z=四边形半径至少要几个像素
// 输出：return 顶点位置偏移；AlphaOut；UVOut

float3 seed = LocalPos / BoxSize + 0.5;
float speedK = 1.0 + floor(Seed.y * 8.0) / 16.0;
float3 q = seed + Offset.xyz * speedK - CamMod.xyz;
float3 rel = (frac(q) - 0.5) * BoxSize;

// 飘：每片自己的摆动，加上按世界位置算的一团一团的气流(相邻的雪花一起偏)
float ph = Seed.x * 6.2831853;
float3 wa = (rel / BoxSize + CamMod.xyz) * 6.2831853;
float3 sway = float3(sin(Time * (1.3 + Seed.z) + ph), cos(Time * (1.1 + Seed.w * 0.9) + ph * 1.7), 0.35 * sin(Time * 1.7 + ph * 2.3));
float3 gust = float3(sin(wa.y * 2.0 + wa.z * 3.0 + Time * 0.9), sin(wa.x * 2.0 - wa.z * 2.0 + Time * 0.7), 0.3 * sin(wa.x * 3.0 + wa.y * 2.0 + Time * 0.5));
rel += (sway + gust * 1.6) * Shape.y;

float3 toCamera = -rel;                             // 网格组件每帧就放在相机位置
float dist = length(toCamera);
float size = Shape.x * lerp(0.55, 1.7, Seed.z * Seed.z);
// 贴近镜头的雪花是虚的：放大、变淡
float blur = 1.0 + saturate(1.0 - dist / max(Shape.z, 1.0)) * 1.6;
float pixel = dist * 2.0 * GetTanHalfFieldOfView().x * ResolvedView.ViewSizeAndInvSize.z;
float radius = max(size * blur, pixel * Atlas.z);       // 贴图里雪花只占四边形中间一小团，四边形至少要这么多个像素
float shrink = size * blur / radius;
float alpha = shrink * shrink / (blur * blur);

alpha *= saturate((Intensity - Seed.x) * 12.0);
alpha *= smoothstep(Fade.x, Fade.y, dist);
float edge = max(max(abs(rel.x), abs(rel.y)), abs(rel.z)) / (BoxSize * 0.5);
alpha *= 1.0 - smoothstep(0.80, 1.0, edge);
if (Fade.z > 0.0) alpha *= smoothstep(Fade.z * 0.6, Fade.z, dist);

float2 ouv = (rel.xy + OccRel.xy) / OccInfo.x + 0.5;
if (OccInfo.z > 0.5 && all(abs(ouv - 0.5) < 0.495))
{
	float depth = Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv, 0).r;
	// 挡雪的范围往外扩一圈(OccInfo.w 厘米)：前后左右各多查一个点，取最高的那个顶面。屋檐、墙根、门窗洞外面这一圈都不下。
	float margin = OccInfo.w / OccInfo.x;
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + float2(margin, 0.0), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - float2(margin, 0.0), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + float2(0.0, margin), 0).r);
	depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - float2(0.0, margin), 0).r);
	if (Shape.w > 0.5)
	{
		// 远层的一片雪幕有两三米宽：左右两边各多查两个点，免得中心在街上的雪幕半边伸进旁边的楼里。
		float2 sideUV = ResolvedView.ViewRight.xy * (radius + OccInfo.w) / OccInfo.x;
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + sideUV, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - sideUV, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv + sideUV * 0.5, 0).r);
		depth = min(depth, Texture2DSampleLevel(Occ, GlobalPointClampedSampler, ouv - sideUV * 0.5, 0).r);
	}
	// 快落到面上时淡出。远层的一片雪幕有一两米大：整片都在顶面以上才画，不然下半片会从天花板里伸进屋
	float above = rel.z + OccRel.z + depth;
	// 近层的雪花按四边形最低的角算(自转时角能低出 1.42 个半径)：四边形碰到面之前就淡完，不会从薄屋顶的天花板里露出来
	alpha *= Shape.w > 0.5 ? saturate((above - radius) / (radius * 0.5)) : saturate((above - radius * 1.42) / 10.0);
}
float3 vehicleDelta = rel - VehCenter.xyz;
if (VehCenter.w > 0.5 && abs(dot(vehicleDelta, VehX.xyz)) < 1.0 && abs(dot(vehicleDelta, VehY.xyz)) < 1.0 && abs(dot(vehicleDelta, VehZ.xyz)) < 1.0) alpha = 0.0;

// 正对屏幕的四边形，绕视线自转；再压扁一下假装在翻滚
float2 corner = UV0 * 2.0 - 1.0;
if (Shape.w < 0.5)
{
	corner.x *= 0.62 + 0.38 * abs(sin(Time * (2.0 + 3.0 * Seed.y) + ph));
	float angle = Seed.w * 6.2831853 + Time * (Seed.x - 0.5) * 3.0;
	float sinA = sin(angle);
	float cosA = cos(angle);
	corner = float2(corner.x * cosA - corner.y * sinA, corner.x * sinA + corner.y * cosA);
}
float3 outPos = rel;
if (alpha > 0.002) outPos += (ResolvedView.ViewRight * corner.x - ResolvedView.ViewUp * corner.y) * radius;

float index = floor(Seed.x * Atlas.x * Atlas.y * 0.999);
AlphaOut = alpha;
UVOut = (float2(fmod(index, Atlas.x), floor(index / Atlas.x)) + lerp(0.01, 0.99, UV0)) / Atlas.xy;
return outPos - LocalPos;
