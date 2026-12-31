// 水花材质(M_WeatherSplash)顶点阶段的 Custom 节点函数体。网格同雨丝(一堆四边形，顶点位置=随机种子)。
// 每个粒子循环播放一段水花序列帧，每播完一轮换一个随机位置；落点高度从遮挡图里取(自顶向下看到的第一个面)，
// 所以水花会出现在地面、屋顶、台阶上，头上有遮挡的地方没有。
//
// 输入(和雨丝同名的含义相同)：
//   LocalPos UV0 BoxSize CamMod Intensity OccRel OccInfo Occ
//   Seed      x=播放相位 y=寿命和大小的随机 z=出现的先后 w=用哪一种水花
//   Time      天气时间(秒，每小时回绕)
//   Shape     x=半宽(厘米) y=高(厘米) z=一轮的秒数
//   WaterRel  xy=网格组件位置 - 水位图(0,0)格原点 z=水位图每边格数 w=1/格边长
//   WaterTex  水位图(见 weather_ground.hlsl)
//   CompZ     网格组件的世界高度(厘米)，和水位比较用
// 输出：return 顶点位置偏移；AlphaOut；UVOut(8x8 序列帧里的坐标)

float life = Shape.z * (0.8 + 0.5 * Seed.y);
float phase = Time / life + Seed.x * 61.0;
float cycle = floor(phase);
float age = phase - cycle;
// 每一轮跳到一个新位置：加法递推的低差异序列，同一个粒子相邻两轮离得远
float2 jump = frac(Seed.zw * 7.0 + cycle * float2(0.7548777, 0.5698403));
float2 q = LocalPos.xy / BoxSize + 0.5 + jump - CamMod.xy;
float2 rel = (frac(q) - 0.5) * BoxSize;

float alpha = saturate((Intensity - Seed.z) * 12.0);
// 离相机远了就淡掉：远处的水花挤在一起会连成一条亮带
alpha *= 1.0 - smoothstep(0.55, 0.95, length(rel) / (BoxSize * 0.5));

float z = 0.0;
float2 ouv = (rel + OccRel.xy) / OccInfo.x + 0.5;
if (OccInfo.z > 0.5 && all(abs(ouv - 0.5) < 0.49))
{
	// 周围 4 个像素：x=(0,1) y=(1,1) z=(1,0) w=(0,0)
	float4 d4 = Occ.GatherRed(GlobalPointClampedSampler, ouv);
	float2 t = ouv * OccInfo.y - 0.5;
	float2 f = frac(t);
	float depth;
	if (max(max(d4.x, d4.y), max(d4.z, d4.w)) - min(min(d4.x, d4.y), min(d4.z, d4.w)) < 12.0)
	{
		depth = lerp(lerp(d4.w, d4.z, f.x), lerp(d4.x, d4.y, f.x), f.y);   // 平缓的地方按位置插值
	}
	else
	{
		// 高差大(墙边、屋檐、台阶)：挪到最近那个像素的中心，用它自己的高度，免得水花悬在半空
		float2 pick = step(0.5, f);
		depth = pick.y < 0.5 ? (pick.x < 0.5 ? d4.w : d4.z) : (pick.x < 0.5 ? d4.x : d4.y);
		float2 centerUV = (floor(t) + pick + 0.5) / OccInfo.y;
		rel = (centerUV - 0.5) * OccInfo.x - OccRel.xy + (Seed.xy - 0.5) * (OccInfo.x / OccInfo.y) * 0.5;
	}
	z = -OccRel.z - depth;
}
else
{
	alpha = 0.0;
}
// 落在水面上的不画(水面自己有涟漪)
float2 cellPos = (rel + WaterRel.xy) * WaterRel.w;
float2 cellIndex = floor(cellPos);
if (cellIndex.x >= 0.0 && cellIndex.y >= 0.0 && cellIndex.x < WaterRel.z && cellIndex.y < WaterRel.z)
{
	float4 corner = WaterTex.Load(int3(int2(cellIndex), 0));
	if (corner.x > -1.0e8)
	{
		float2 cf = cellPos - cellIndex;
		float level = lerp(lerp(corner.x, corner.y, cf.x), lerp(corner.z, corner.w, cf.x), cf.y);
		if (CompZ + z < level + 6.0) alpha = 0.0;
	}
}

float3 center = float3(rel, z + 0.8);
float3 toCamera = -center;                          // 网格组件每帧就放在相机位置
float dist = length(toCamera);
float3 right = cross(float3(0.0, 0.0, 1.0), toCamera);
float rightLength = length(right);
right = rightLength > 1.0e-3 ? right / rightLength : float3(1.0, 0.0, 0.0);
float size = (0.55 + 0.6 * Seed.y) * (1.0 + dist / 3000.0);     // 远处稍微放大一点，不至于小到看不见
float3 outPos = center;
// 序列帧每格里落点在离底边 20% 的地方(make_weather_textures.py 的 SPLASH_GROUND)。只画落点以上的那 80%：
// 落点以下的部分埋在面里，从上面看本来就看不见，屋顶薄的话反而会从天花板里露出来。
float v = UV0.y * 0.80;
if (alpha > 0.002) outPos += right * ((UV0.x * 2.0 - 1.0) * Shape.x * size) + float3(0.0, 0.0, (0.80 - v) * Shape.y * size);

float frame = min(floor(age * 16.0), 15.0);
float variant = floor(Seed.w * 3.999);
float2 cell = float2(fmod(frame, 8.0), variant * 2.0 + floor(frame / 8.0));
AlphaOut = alpha;
UVOut = (cell + float2(lerp(0.004, 0.996, UV0.x), lerp(0.004, 0.996, v))) / 8.0;
return outPos - LocalPos;
