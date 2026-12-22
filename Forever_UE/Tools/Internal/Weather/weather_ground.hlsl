// 地面贴花三个材质(颜色/法线/粗糙度)共用的 Custom 节点函数体，由 build_weather_assets.py 原样贴进去。
// 三个材质各接其中一个输出，用不到的那部分由着色器编译器自己裁掉。
//
// 输入：
//   Rel        像素世界坐标 - 遮挡图中心(xy=中心的世界坐标，z=拍遮挡图的相机高度)。中心是整数厘米，相减不丢精度。
//   WorldZ     像素的世界高度(厘米)
//   Anchor     xy = 遮挡图中心对 PERIOD 取模(C++用双精度算)：(Rel.xy + Anchor.xy) 就是按 PERIOD 回绕的世界坐标
//   OccInfo    x=遮挡图覆盖的边长(厘米) y=边上的像素数 z=遮挡图有没有内容(0/1)
//   OccCenter  遮挡图中心的世界坐标(厘米)：Rel.xy + OccCenter.xy = 像素的世界坐标(地图不过十公里见方，单精度够用)
//   TerrainMap 整张地图的地形图(C++开局建一次)：一个格点一个像素(一格 10 米)，R=高度(厘米) GB=平滑法线的 xy
//   TerrainInfo x,y=地形图的宽高(格点数) z=有没有(0/1)
//   Sky0..Sky3 天空可见度图：从四个斜方向(离竖直 40 度，方位角 22.5/112.5/202.5/292.5 度)正交拍的场景深度(厘米)
//   SkyCenter0..3  各张图的拍摄相机位置 - (OcclusionCenter.xy, 拍遮挡图的相机高度)：Rel - SkyCenterN = 像素相对那台相机的位置
//   SkyInfo    x=天空可见度图覆盖的边长(厘米) y=边上的像素数 z=四张图是不是都拍过了(0/1)
//   WaterGrid  xy=遮挡图中心 - 水位图(0,0)格原点的世界坐标(厘米) z=水位图每边格数 w=1/格边长
//   Occ        遮挡图：自顶向下正交拍的场景深度(厘米)。顶面的世界高度 = 相机高度 - 深度
//   WaterTex   水位图：每格 4 个角"浪尖能到的高度"(基准水位+浪幅，厘米，RGBA=(x,y)(x+1,y)(x,y+1)(x+1,y+1))，没水的格是 -1e9
//   Trail0..3  地面痕迹图(ForeverTrailFrameworkComponent：脚印和车辙)，分四级：第 0 级最细、盖得最小，每往上一级边长翻倍、像素粗一倍。
//              都按世界坐标回绕：R=压得多深(0~1，随时间淡掉) G=压的高度/2048 厘米的小数部分
//   TrailInfo  x=第 0 级覆盖的边长(厘米，PERIOD 的整数分之一) y=边上的像素数(各级一样) z=有几级(0=没有) w=窗口边上不用的宽度(厘米)
//   TrailCenter0..3 xy=各级窗口的中心 - OcclusionCenter.xy。离中心 (边长/2 - TrailInfo.w) 以内的内容有效
//   Field/Ripple/SnowDetail  make_weather_textures.py 生成的三张数据贴图
//   Rain Wetness Puddle SnowCover Time  MPC_Weather 里的天气状态(Rain=现在下得多大，另外三个是地面积累下来的状态)
//   Debug      调试显示(组件属性 debugView)：1 时颜色贴花直接画 红=露天程度 绿=坡度挂不挂得住雪 蓝=是不是被认作地形
// 输出：
//   return     颜色贴花：rgb=底色 a=不透明度(按 结果 = 原底色×(1-a) + rgb×a 混合；变湿=往黑里混)
//   NormalOut  法线贴花：xyz=世界空间法线 a=不透明度
//   RoughOut   粗糙度贴花：r=粗糙度 g=高光 b=金属度 a=不透明度

struct FWeatherGroundFn
{
	// 3-4-5 直角三角形的旋转(约 53 度)：旋转后的平铺只要"周期/平铺尺寸"是 5 的倍数，仍然按 PERIOD 回绕。
	float2 Rot(float2 v) { return float2(v.x * 0.6 - v.y * 0.8, v.x * 0.8 + v.y * 0.6); }
	float2 Unrot(float2 v) { return float2(v.x * 0.6 + v.y * 0.8, -v.x * 0.8 + v.y * 0.6); }
	// 5-12-13 的旋转(约 67 度)：周期/平铺尺寸得是 13 的倍数。
	float2 Rot13(float2 v) { return float2(v.x * 5.0 - v.y * 12.0, v.x * 12.0 + v.y * 5.0) / 13.0; }
	float2 Unrot13(float2 v) { return float2(v.x * 5.0 + v.y * 12.0, -v.x * 12.0 + v.y * 5.0) / 13.0; }
	// 从一个斜方向看，一个点到天上这一路通不通。rel=这个点相对那台拍摄相机的位置，dir=相机看的方向(斜着朝下)。
	// 相机的右=水平、垂直于 dir，上=dir×右，同 C++ 里摆相机用的 FRotationMatrix::MakeFromXY(dir, right)。
	// 那张图上存的面不比这个点近(留一点余量 slack)就是通的；按双线性权重混周围 4 个像素的判断。
	float SkyTap(Texture2D map, float3 rel, float3 dir, float3 right, float3 up, float slack, float size, float pixels)
	{
		float2 uv = float2(dot(rel, right), -dot(rel, up)) / size + 0.5;
		float4 stored = map.GatherRed(GlobalPointClampedSampler, uv);
		float4 open = saturate((stored - dot(rel, dir) + slack + 8.0) / 8.0);
		float2 f = frac(uv * pixels - 0.5);
		return lerp(lerp(open.w, open.z, f.x), lerp(open.x, open.y, f.x), f.y);
	}
	// 像素在这个斜方向上的露天程度(0~1)。normal=像素所在面的法线，t1/t2=这个面上互相垂直的两个方向，spin=最外一个取样点的偏移(长度=柔化半径，厘米)。
	// 余量=一个像素的错位在这个面上带来的深度差(面越斜着对这个方向越大)，平地上约 13 厘米。它必须比"紧贴外墙内侧的地面沿这条斜线
	// 到墙外皮的距离"(墙厚十几厘米，约 20 厘米)小，不然墙根会出一条雪线——所以这张图要 10 厘米一个像素。
	// 柔化：在像素所在的面上、周围 spin 这么远以内取 4 个点(转着圈由近到远，每帧每个像素转的角度不一样，时间上平均下来是一片均匀的圆)，
	// 看其中通的比例。**过半才开始算露天**(比例 0.5 → 0，1 → 1)：这样渐变只长在"通"的那一侧，雪线往外退一个柔化半径；
	// 墙里面紧贴墙根的点周围通的比例到不了一半(墙外那一半顶多占小半个圆)，所以不会隔着墙把雪渗进屋——直接取平均就会。
	// floating(进来、出去都是它)：像素是不是"浮"在这张图记下的面前面。拍进了图的东西，图上它那个位置记的深度不会比它自己远(顶多差一个余量)；
	// 周围 4 个像素记的面都比它远出一截，说明它没被拍进去——是会动的东西(车、人)。四张图里有一张这么说就算。
	float SkyOpen(Texture2D map, float3 rel, float3 dir, float3 normal, float3 t1, float3 t2, float2 spin, float size, float pixels, inout float floating)
	{
		float3 right = normalize(float3(-dir.y, dir.x, 0.0));
		float3 up = cross(dir, right);
		float2 uv = float2(dot(rel, right), -dot(rel, up)) / size + 0.5;
		if (max(abs(uv.x - 0.5), abs(uv.y - 0.5)) > 0.48) return 0.0;
		float facing = max(dot(normal, -dir), 0.25);
		float slack = 4.0 + size / pixels * 1.1 * sqrt(saturate(1.0 - facing * facing)) / facing;
		float4 here = map.GatherRed(GlobalPointClampedSampler, uv);
		floating = max(floating, saturate((min(min(here.x, here.y), min(here.z, here.w)) - dot(rel, dir) - slack - 14.0) / 22.0));
		// 判断的是顺着飘落方向再往里 18 厘米的那个点：取样点会横向偏出去，往里挪一点才一定隔着整面墙。顶棚下的雪线只是跟着外移 18 厘米。
		rel.xy += normalize(dir.xy) * 18.0;
		float sum = 0.0;
		float2 o = spin;
		for (int tap = 0; tap < 4; tap++)
		{
			float2 p = o * sqrt((tap + 0.5) * 0.25);           // 半径按面积均分：0.35、0.61、0.79、0.94 倍
			sum += SkyTap(map, rel + t1 * p.x + t2 * p.y, dir, right, up, slack, size, pixels);
			o = float2(-0.7373 * o.x - 0.6755 * o.y, 0.6755 * o.x - 0.7373 * o.y);   // 转 137.5 度(黄金角)
		}
		return saturate(sum * 0.5 - 1.0);
	}
	// 读一级痕迹图：返回 x=压得多深 yz=深度沿 x/y 方向的差(坑沿的坡度)。
	// 周围 4 个像素各自和这个像素比高度(桥上桥下、楼上屋顶靠这个区分)，对得上的才算数，再按双线性权重混。不能先混再比：
	// 高度(G)一混，印子边上那一圈会混进旁边没盖过的像素的高度，比不上，印子就被裁成一格一格的硬边方块。
	float3 TrailRead(Texture2D map, SamplerState ss, float2 wp, float worldZ, float size, float pixels)
	{
		float2 uv = wp / size;
		float4 r = map.GatherRed(ss, uv);
		float4 g = map.GatherGreen(ss, uv);
		float4 gap = abs(frac(worldZ / 2048.0 - g + 0.5) - 0.5) * 2048.0;
		float4 d = r * saturate((45.0 - gap) / 15.0);
		float2 f = frac(uv * pixels - 0.5);
		float depth = lerp(lerp(d.w, d.z, f.x), lerp(d.x, d.y, f.x), f.y);
		float raw = lerp(lerp(r.w, r.z, f.x), lerp(r.x, r.y, f.x), f.y);
		// 坑沿的坡度：往两边各隔一个像素取深度差。最细的一级像素才 1.6 厘米，隔这么近量出来的全是印章的锯齿，所以至少隔 3 厘米。
		// 高度对不上的那部分按同样的比例去掉。
		float2 apart = float2(max(1.0 / pixels, 3.125 / size), 0.0);
		float dx = map.SampleLevel(ss, uv + apart.xy, 0).r - map.SampleLevel(ss, uv - apart.xy, 0).r;
		float dy = map.SampleLevel(ss, uv + apart.yx, 0).r - map.SampleLevel(ss, uv - apart.yx, 0).r;
		return float3(depth, float2(dx, dy) * (raw > 1.0e-4 ? depth / raw : 1.0));
	}
	// 一级痕迹图对这个像素的贡献。fromCenter=像素相对这一级窗口中心的位置，remain=还没被更细的级占掉的权重(进来、出去都是它)。
	// 像素在这一级的有效范围里就全用这一级；快到边上的 3 米里权重渐渐让给下一级，两级的接缝不跳。
	float3 TrailLevel(Texture2D map, SamplerState ss, float2 wp, float worldZ, float2 fromCenter, float size, float pixels, float margin, inout float remain)
	{
		float weight = saturate((size * 0.5 - margin - max(abs(fromCenter.x), abs(fromCenter.y))) / 300.0) * remain;
		if (weight <= 0.0) return float3(0.0, 0.0, 0.0);
		remain -= weight;
		return weight * TrailRead(map, ss, wp, worldZ, size, pixels);
	}
	// 一层涟漪(Lagarde 的做法)：rp.r=1-到落点距离/半径，rp.a=这个落点的时间相位。返回落点指向外的方向上的法线偏移量。
	// 每个落点每一轮随机决定打不打、打多重(weight 越大打的越多)：同一个位置不会一轮接一轮规律地冒圈。
	float Ring(float4 rp, float time, float weight)
	{
		float t = rp.a + time;
		float cycle = floor(t);
		float dropFrac = t - cycle;
		float gate = frac(sin(cycle * 12.9898 + floor(rp.a * 32.0) * 4.1414) * 43758.5453);   // 贴图里相位是 32 档，档号当落点编号
		float hit = step(gate, lerp(0.2, 0.8, weight)) * lerp(0.55, 1.0, frac(gate * 7.31));
		float timeFrac = dropFrac - 1.0 + rp.r;
		float dropFactor = saturate(0.2 + weight * 0.8 - dropFrac);
		return hit * dropFactor * rp.r * sin(clamp(timeFrac * 9.0, 0.0, 3.0) * 3.14159265) * step(0.001, weight);
	}
};
FWeatherGroundFn Fn;

const float PERIOD = 51200.0;   // 世界锚点周期(厘米)。所有平铺尺寸都是它的整数分之一，C++里同名常量
const float GRAD = 16.0;        // T_WeatherField 梯度通道的缩放(make_weather_textures.py 的 FIELD_GRAD_SCALE)

// ---- 1. 像素的几何法线：贴花在底色之前画，读不到材质法线，从深度重建。四邻里每个方向挑深度更接近的那一侧，物体轮廓上不出错 ----
float2 sv = Parameters.SvPosition.xy;
float2 texel = View.BufferSizeAndInvSize.zw;
float2 bufferUV = sv * texel;
float zc = LookupDeviceZ(bufferUV);
float zl = LookupDeviceZ(bufferUV - float2(texel.x, 0.0));
float zr = LookupDeviceZ(bufferUV + float2(texel.x, 0.0));
float zu = LookupDeviceZ(bufferUV - float2(0.0, texel.y));
float zd = LookupDeviceZ(bufferUV + float2(0.0, texel.y));
float3 pc = SvPositionToResolvedTranslatedWorld(float4(sv, zc, 1.0));
float3 pl = SvPositionToResolvedTranslatedWorld(float4(sv - float2(1.0, 0.0), zl, 1.0));
float3 pr = SvPositionToResolvedTranslatedWorld(float4(sv + float2(1.0, 0.0), zr, 1.0));
float3 pu = SvPositionToResolvedTranslatedWorld(float4(sv - float2(0.0, 1.0), zu, 1.0));
float3 pd = SvPositionToResolvedTranslatedWorld(float4(sv + float2(0.0, 1.0), zd, 1.0));
float3 dPdx = abs(zl - zc) < abs(zr - zc) ? pc - pl : pr - pc;
float3 dPdy = abs(zu - zc) < abs(zd - zc) ? pc - pu : pd - pc;
float3 gn = cross(dPdy, dPdx);
float gnLength = length(gn);
gn = gnLength > 1.0e-12 ? gn / gnLength : float3(0.0, 0.0, 1.0);
float3 toCamera = ResolvedView.TranslatedWorldCameraOrigin - pc;
if (dot(gn, toCamera) < 0.0) gn = -gn;
float dist = length(toCamera);
float3 viewDir = toCamera / max(dist, 1.0);

// ---- 1b. 地形像素换成平滑法线 ----
// 没细化的地形 10 米一个格、两个大三角形，深度重建的法线一个三角形一个朝向："太陡挂不住雪"按它算的话相邻两个面雪量差一截，
// 雪的法线里也带着它，盖上雪后一个个面清清楚楚。地形图里有每个格点的高度和按前后左右各一格算的平滑法线：
// 像素的高度和地形(同一条对角线规则拆出来的三角面，同 Map::SampleHeight)对得上就是地形，法线用 4 个格点插值的；
// 对不上的(楼、路、细化过的地形)照旧用深度法线。远处的地形是低精度网格，容差随距离放宽。
float3 nb = gn;
float terrainness = 0.0;
if (TerrainInfo.z > 0.5)
{
	float2 ep = (Rel.xy + OccCenter.xy) / 1000.0;
	float2 e0 = floor(ep);
	if (e0.x >= 0.0 && e0.y >= 0.0 && e0.x < TerrainInfo.x - 1.0 && e0.y < TerrainInfo.y - 1.0)
	{
		float2 ef = ep - e0;
		int3 ec = int3(int2(e0), 0);
		float4 t00 = TerrainMap.Load(ec);
		float4 t10 = TerrainMap.Load(ec + int3(1, 0, 0));
		float4 t01 = TerrainMap.Load(ec + int3(0, 1, 0));
		float4 t11 = TerrainMap.Load(ec + int3(1, 1, 0));
		float terrainZ;
		if (abs(t10.r - t01.r) < abs(t00.r - t11.r))
		{
			terrainZ = ef.x + ef.y <= 1.0 ? t00.r + ef.x * (t10.r - t00.r) + ef.y * (t01.r - t00.r)
				: t11.r + (1.0 - ef.x) * (t01.r - t11.r) + (1.0 - ef.y) * (t10.r - t11.r);
		}
		else
		{
			terrainZ = ef.x >= ef.y ? t00.r + ef.x * (t10.r - t00.r) + ef.y * (t11.r - t10.r)
				: t00.r + ef.y * (t01.r - t00.r) + ef.x * (t11.r - t01.r);
		}
		float2 smoothXY = lerp(lerp(t00.gb, t10.gb, ef.x), lerp(t01.gb, t11.gb, ef.x), ef.y);
		float3 smoothN = float3(smoothXY, sqrt(saturate(1.0 - dot(smoothXY, smoothXY))));
		// 容差随距离放宽：相机离得远(或飞得高)时地形只显示低精度的网格，20 米甚至 40 米一格，和按 10 米格点算的高度能差出好几米。
		float terrainTol = 60.0 + dist * 0.04;
		terrainness = (1.0 - smoothstep(terrainTol, terrainTol * 2.0, abs(WorldZ - terrainZ))) * smoothstep(0.2, 0.45, gn.z);   // 贴着地面的竖直墙根不算
		nb = normalize(lerp(gn, smoothN, terrainness));
	}
}

// ---- 2. 世界锚定的贴图坐标，导数用上面挑过边的那一对，轮廓上不会选错 mip ----
float2 wp = Rel.xy + Anchor.xy;
float2 wr = Fn.Rot(wp);
float2 gx = dPdx.xy;
float2 gy = dPdy.xy;
float2 grx = Fn.Rot(gx);
float2 gry = Fn.Rot(gy);
float tileA = PERIOD / 15.0;    // 34 米：大块的高低
float tileB = PERIOD / 40.0;    // 12.8 米(转过的)：中等起伏
float tileS = PERIOD / 100.0;   // 5.12 米：积雪厚薄的小尺度
float tileG = PERIOD / 400.0;   // 1.28 米(转过的)：颗粒
float tileS2 = PERIOD / 25.0;   // 20.5 米(转过的)：远处接替 5 米那层
float tileM = PERIOD / 3.0;     // 171 米：一大片一大片的多和少
float tileL = PERIOD;           // 512 米
float4 fa = Texture2DSampleGrad(Field, FieldSampler, wp / tileA, gx / tileA, gy / tileA);
float4 fb = Texture2DSampleGrad(Field, FieldSampler, wr / tileB, grx / tileB, gry / tileB);
// 去循环(照地形材质的做法，Tools/TerrainMaterial/terrain_material.hlsl)：
// 小尺度的坐标按中尺度的梯度扭一下(±1.5 米)，5 米一格的图案不再横平竖直地对齐；远处换成放大、转过角度的另一层；再叠两个大尺度。
float2 warp = (fb.gb * 2.0 - 1.0) * 55.0;      // 扭半米打散对齐。2026-12-23 试过 1.5 米：积到一半时雪被扯成大理石一样的漩涡纹
float4 fs = Texture2DSampleGrad(Field, FieldSampler, (wp + warp) / tileS + 0.37, gx / tileS, gy / tileS);
float4 fs2 = Texture2DSampleGrad(Field, FieldSampler, (wr + Fn.Rot(warp)) / tileS2 + 0.71, grx / tileS2, gry / tileS2);
float4 fm = Texture2DSampleGrad(Field, FieldSampler, wp / tileM + 0.61, gx / tileM, gy / tileM);
float4 fl = Texture2DSampleGrad(Field, FieldSampler, wp / tileL + 0.23, gx / tileL, gy / tileL);
float4 fg = Texture2DSampleGrad(Field, FieldSampler, wr / tileG, grx / tileG, gry / tileG);

// ---- 3. 露天程度：像素得贴着遮挡图记的顶面。低于顶面=头上有东西遮着(室内、桥下、树下)；高于顶面=没拍进遮挡图的活动物体(车、人) ----
float2 ouv = Rel.xy / OccInfo.x + 0.5;
float edge = 0.5 - max(abs(ouv.x - 0.5), abs(ouv.y - 0.5));
float inside = saturate(edge * 16.0) * OccInfo.z;      // 遮挡图边上约 13 米内渐变到"不判断"
// 取样位置按世界噪声抖动一个半像素、正反各取一次，每次按双线性权重混合周围 4 个像素的判断：
// 遮挡的边界是带颗粒的渐变，不是遮挡图一格一格的锯齿(树冠下面、屋檐下面尤其明显)。
float2 occJitter = (float2(fg.a, fb.a) - 0.5) * 3.0 / OccInfo.y;
// 陡坡上相邻两个遮挡图像素记的高度本来就差一截(坡度×像素大小)，取样又抖了一个半像素：容差按坡度放宽，
// 不然山坡上的像素会被当成"不贴着顶面"，雪和水都没了。
float occSlack = OccInfo.x / OccInfo.y * 2.5 * sqrt(saturate(1.0 - gn.z * gn.z)) / max(gn.z, 0.2);   // 按这个三角面实际的坡度(不是平滑法线)
float occSum = 0.0;
float coverSum = 0.0;
float coverHeight = 0.0;
float aboveAll = 1.0e6;
for (int occTap = 0; occTap < 2; occTap++)
{
	float2 tapUV = ouv + (occTap == 0 ? occJitter : -occJitter);
	float4 above = Rel.z + Occ.GatherRed(GlobalPointClampedSampler, tapUV);   // 像素高出顶面多少厘米；4 个像素的顺序 x=(0,1) y=(1,1) z=(1,0) w=(0,0)
	float4 band = saturate((36.0 + occSlack - abs(above)) / 22.0);            // 上下 14 厘米内算贴着，36 厘米外不算(陡坡放宽)
	float4 under = saturate((-above - 14.0 - occSlack) / 22.0);               // 比顶面低：头上有东西
	float2 tapFrac = frac(tapUV * OccInfo.y - 0.5);
	occSum += lerp(lerp(band.w, band.z, tapFrac.x), lerp(band.x, band.y, tapFrac.x), tapFrac.y);
	coverSum += lerp(lerp(under.w, under.z, tapFrac.x), lerp(under.x, under.y, tapFrac.x), tapFrac.y);
	coverHeight = max(coverHeight, max(max(-above.x, -above.y), max(-above.z, -above.w)));   // 头上的东西有多高
	aboveAll = min(aboveAll, min(min(above.x, above.y), min(above.z, above.w)));             // 像素比附近所有顶面都高出多少
}
float exposure = occSum * 0.5;
// 比附近 8 个遮挡图像素记的顶面都高出一截：它不在遮挡图里，是会动的东西(车、人)，不画。
// (只按上面的容差判断不够：容差是按表面的陡峭程度放宽的，人腿、车身侧面这些陡的面会被放进来，小腿上就挂了一层雪。
// 山坡、屋顶这些拍进了遮挡图的陡面，附近总有一个像素记的顶面不比它低，不受这条影响。)
// 头上另有东西的活动物体(站在树下的人)这里认不出来，下面查天空可见度图时再补一条。
float movable = saturate((aboveAll - 14.0) / 22.0);
// 头上有遮挡的像素：看四个斜方向有几个能通到天上(天空可见度)。雨雪是斜着飘下来的——小树冠下面四面都通，照样铺满；
// 顶棚下面靠外的一段只有朝外的一两个方向通，越往里越少；屋里四面是墙，一个都不通。两个方向通就算完全露天，一个算三分之二。
// 四个方向能伸进去的距离不一样(约 0.3 倍和 0.8 倍顶棚高度)。每个方向的"通不通"是柔化过的(见 SkyOpen)：
// 有雪和没雪之间是一段渐变，不是一条线；顶棚越高渐变越宽(0.15 倍顶棚高度，30~60 厘米)。只算离相机 65 米以内的。
float cover = coverSum * 0.5;
if (SkyInfo.z > 0.5 && cover > 0.01 && dist < 6500.0)
{
	// 取样点在像素所在的面上挪(地面上就是水平挪，墙上沿着墙挪)。
	float3 skyT1 = abs(nb.y) > 0.99 ? float3(1.0, 0.0, 0.0) : normalize(float3(nb.z, 0.0, -nb.x));
	float3 skyT2 = cross(nb, skyT1);
	// 每个像素、每一帧转一个不同的角度：单帧是细颗粒，画面的时间抗锯齿把它平均成平滑的渐变。
	float skyAngle = InterleavedGradientNoise(sv, ResolvedView.StateFrameIndexMod8) * 6.2831853;
	float2 spin = float2(cos(skyAngle), sin(skyAngle)) * clamp(coverHeight * 0.15, 30.0, 60.0);
	float floating = 0.0;
	float sky = Fn.SkyOpen(Sky0, Rel - SkyCenter0.xyz, float3(0.5939, 0.2460, -0.7660), nb, skyT1, skyT2, spin, SkyInfo.x, SkyInfo.y, floating)
		+ Fn.SkyOpen(Sky1, Rel - SkyCenter1.xyz, float3(-0.2460, 0.5939, -0.7660), nb, skyT1, skyT2, float2(-spin.y, spin.x), SkyInfo.x, SkyInfo.y, floating)
		+ Fn.SkyOpen(Sky2, Rel - SkyCenter2.xyz, float3(-0.5939, -0.2460, -0.7660), nb, skyT1, skyT2, -spin, SkyInfo.x, SkyInfo.y, floating)
		+ Fn.SkyOpen(Sky3, Rel - SkyCenter3.xyz, float3(0.2460, -0.5939, -0.7660), nb, skyT1, skyT2, float2(spin.y, -spin.x), SkyInfo.x, SkyInfo.y, floating);
	// 头上有东西时(树下、路灯横臂下、顶棚边上)光看遮挡图分不出"人站在棚下"和"棚下的一面墙"，靠斜拍的图：人和车没被拍进去，浮在图上记的面前面。
	movable = max(movable, floating);
	// 两部分相加："贴着顶面"的那一份直接露天，"头上有东西"的那一份看斜方向——取样的 8 个像素里两种各占一些时(顶棚的边上、
	// 路灯横臂和树枝这类细东西下面)，加起来才是完整的露天程度。取两者里大的那个的话，这些地方会平白掉到一半，地上留一条雪变薄的带子。
	exposure = saturate(exposure + saturate(sky / 1.5) * cover * saturate((6500.0 - dist) / 1500.0));
}
exposure *= 1.0 - movable;
exposure = lerp(1.0, exposure, inside);
// 水面以下、浪刷得到的岸边不算(水面材质自己画涟漪)
float2 cellPos = (Rel.xy + WaterGrid.xy) * WaterGrid.w;
float2 cellIndex = floor(cellPos);
if (cellIndex.x >= 0.0 && cellIndex.y >= 0.0 && cellIndex.x < WaterGrid.z && cellIndex.y < WaterGrid.z)
{
	float4 corner = WaterTex.Load(int3(int2(cellIndex), 0));
	if (corner.x > -1.0e8)
	{
		float2 cf = cellPos - cellIndex;
		float level = lerp(lerp(corner.x, corner.y, cf.x), lerp(corner.z, corner.w, cf.x), cf.y);
		exposure *= saturate((WorldZ - level - 4.0) / 16.0);
	}
}

// ---- 4. 积雪：阈值随 SnowCover 降低，高的地方先白；薄处是星星点点的霜，厚处连成片，边缘按高度场鼓起来 ----
// 15~60 米外小尺度换成放大 4 倍、转过角度的那一层：按"保持对比度"的公式混(两层各一半时方差不会掉)，覆盖面积和积雪量的对应关系不变。
float macroF = smoothstep(1500.0, 6000.0, dist) * 0.85;
float snowSmall = 0.5 + ((1.0 - macroF) * (fs.r - 0.5) + macroF * (fs2.r - 0.5)) * rsqrt((1.0 - macroF) * (1.0 - macroF) + macroF * macroF);
float2 snowSmallGrad = lerp((fs.gb * 2.0 - 1.0) / tileS, Fn.Unrot(fs2.gb * 2.0 - 1.0) / tileS2, macroF);
// 两个大尺度(171 米、512 米)让有的坡白得多、有的少，远看不是均匀的花纹。它们把分布拉宽了 ±0.25，阈值的范围跟着放宽。
float snowNoise = fa.r * 0.45 + snowSmall * 0.55 + (fm.r - 0.5) * 0.30 + (fl.r - 0.5) * 0.20;
float2 snowGrad = ((fa.gb * 2.0 - 1.0) * (0.45 / tileA) + snowSmallGrad * 0.55) * GRAD;   // 每厘米
// 半露天的地方(顶棚下靠外的一段)按"积得少"算：雪变稀、露出地面，而不是整片雪变透明。
float snowThreshold = 1.25 - SnowCover * exposure * 1.8;
float snowGrain = fb.a * 0.5 + fg.a * 0.5;           // 边缘的一点碎边
float snowHeight = (snowNoise + (snowGrain - 0.5) * 0.05 - snowThreshold) / 0.30;
// 脚印和车辙：压过的地方雪被压实——薄的地方露出地面，厚的地方凹下去、颜色发暗发蓝。高度对不上的(桥上桥下、楼上屋顶)不算。
float imprint = 0.0;
float imprintRim = 0.0;
float2 imprintSlope = float2(0.0, 0.0);
// 痕迹图分四级(近处细、远处粗)：从最细的一级找起，像素落在哪一级的有效范围里就读哪一级，一级的边上和下一级混。四张图用同一个取样器(回绕、双线性)。
if (TrailInfo.z > 0.5 && SnowCover > 0.001)
{
	float trailRemain = 1.0;
	float3 trail = Fn.TrailLevel(Trail0, Trail0Sampler, wp, WorldZ, Rel.xy - TrailCenter0.xy, TrailInfo.x, TrailInfo.y, TrailInfo.w, trailRemain);
	if (TrailInfo.z > 1.5 && trailRemain > 0.0) trail += Fn.TrailLevel(Trail1, Trail0Sampler, wp, WorldZ, Rel.xy - TrailCenter1.xy, TrailInfo.x * 2.0, TrailInfo.y, TrailInfo.w, trailRemain);
	if (TrailInfo.z > 2.5 && trailRemain > 0.0) trail += Fn.TrailLevel(Trail2, Trail0Sampler, wp, WorldZ, Rel.xy - TrailCenter2.xy, TrailInfo.x * 4.0, TrailInfo.y, TrailInfo.w, trailRemain);
	if (TrailInfo.z > 3.5 && trailRemain > 0.0) trail += Fn.TrailLevel(Trail3, Trail0Sampler, wp, WorldZ, Rel.xy - TrailCenter3.xy, TrailInfo.x * 8.0, TrailInfo.y, TrailInfo.w, trailRemain);
	imprint = saturate((trail.x - 0.06) / 0.94);
	imprintSlope = trail.yz * 2.0;                                           // 几厘米深、坑沿很陡：法线往坑里歪
	imprintRim = saturate(length(trail.yz) * 1.5) * (1.0 - imprint);         // 坑沿外面挤起来的一圈
	snowHeight -= imprint * 1.2;
}
float sw = saturate(snowHeight);
float snowBody = sw * sw * (3.0 - 2.0 * sw);
float snowDust = saturate(SnowCover * 5.0) * smoothstep(-0.35, 0.25, snowHeight) * (0.16 + 0.12 * fg.a);   // 雪块外面一圈薄薄的霜
float slopeOk = smoothstep(0.50, 0.80, nb.z);          // 坡度过了 37 度开始挂不住，60 度以上没有：山上太陡的地方本来就少雪或没雪
float snowA = saturate(snowBody + snowDust * (1.0 - snowBody)) * slopeOk * saturate(exposure * 4.0) * step(0.001, SnowCover);
snowA *= 1.0 - 0.30 * imprint;                         // 压实的雪薄：透出一点底下的地面(路面上的车辙发黑)

float tileD = PERIOD / 200.0;   // 2.56 米：雪面的鼓包
float tileF = PERIOD / 800.0;   // 0.64 米(转过的)：细颗粒
float4 sd1 = Texture2DSampleGrad(SnowDetail, SnowDetailSampler, wp / tileD, gx / tileD, gy / tileD);
float4 sd2 = Texture2DSampleGrad(SnowDetail, SnowDetailSampler, wr / tileF, grx / tileF, gry / tileF);
float2 snowSlope = -snowGrad * (6.0 * sw * (1.0 - sw) / 0.30) * 7.0   // 一片雪的边缘：按 7 厘米厚的圆边
	- snowGrad * 16.0 * snowBody                                       // 整片雪面跟着大起伏走
	+ ((sd1.rg * 2.0 - 1.0) * 0.65 + Fn.Unrot(sd2.rg * 2.0 - 1.0) * 0.30) * (1.0 - 0.7 * imprint)   // 压过的地方是平的
	+ imprintSlope;
// 雪粒的闪光：稀疏的亮点，随视线方向明灭，只在近处有
float tileK = PERIOD / 125.0;
float k1 = Texture2DSampleLevel(SnowDetail, SnowDetailSampler, wp / tileK, 0).a;
float k2 = Texture2DSampleLevel(SnowDetail, SnowDetailSampler, wp / tileK * 0.4 + 0.21, 0).a;
float twinkle = frac(k2 + dot(viewDir, float3(31.0, 47.0, 19.0)));
float glint = step(0.975, k1) * smoothstep(0.6, 1.0, twinkle) * saturate(1.0 - dist / 1500.0) * snowA;
snowSlope += (float2(frac(k1 * 73.1), frac(k1 * 91.7)) - 0.5) * 1.4 * glint;

// ---- 5. 变湿和积水：只有平的地方积水，水坑的形状=起伏场低于水位的部分，水位随 Puddle(=雨的强度) 涨 ----
// 起伏场是两个均匀分布的平均(三角分布)：水位 L 以下的面积是 2L²(L<0.5)。水位 = 0.84×Puddle：
// Puddle 0.25 约 9% 的平地有水，0.5 约 35%，0.75 约 73%，1.0 约 95%(大雨时地面几乎全是水，只露出几块高处)。
float relief = fa.r * 0.5 + fb.r * 0.5 + (fg.a - 0.5) * 0.045 + (fm.r - 0.5) * 0.16;   // 最后一项：大尺度上有的路段积水多、有的少
float flatness = smoothstep(lerp(0.975, 0.955, Puddle), 0.997, nb.z);   // 5 度以内算平；雨小时过 13 度不积水，雨大时放宽到 17 度
float puddleDepth = Puddle * exposure * 0.84 - relief - (1.0 - flatness) * 1.2;   // 半露天的地方积水少
float puddleA = smoothstep(0.0, 0.03, puddleDepth) * saturate(exposure * 4.0) * step(0.001, Puddle) * (1.0 - snowA);
float puddleDeep = saturate(puddleDepth / 0.16);
float soak = smoothstep(-0.14, 0.0, puddleDepth) * flatness * exposure * saturate(Puddle * 4.0);   // 水坑外一圈吸饱水的深色
float wet = Wetness * exposure * saturate(nb.z * 1.5 + 0.5);

// ---- 6. 雨点打在水坑里的涟漪：六层不同大小、朝向和节奏，雨越大层数越多、每层打得越密 ----
float2 ripple = float2(0.0, 0.0);
float rainHere = Rain * exposure;
if (rainHere > 0.01 && puddleA > 0.01 && dist < 6000.0)
{
	float2 w13 = Fn.Rot13(wp);
	float2 g13x = Fn.Rot13(gx);
	float2 g13y = Fn.Rot13(gy);
	float2 wn = Fn.Unrot(wp);                // 反向转 53 度
	float2 gnx = Fn.Unrot(gx);
	float2 gny = Fn.Unrot(gy);
	float tile1 = PERIOD / 320.0;   // 1.6 米
	float tile2 = PERIOD / 400.0;   // 1.28 米(转 53 度)
	float tile3 = PERIOD / 250.0;   // 2.05 米(转 -53 度)
	float tile4 = PERIOD / 455.0;   // 1.13 米(转 67 度)
	float tile5 = PERIOD / 195.0;   // 2.63 米(转 67 度)
	float tile6 = PERIOD / 560.0;   // 0.91 米
	float4 r1 = Texture2DSampleGrad(Ripple, RippleSampler, wp / tile1, gx / tile1, gy / tile1);
	float4 r2 = Texture2DSampleGrad(Ripple, RippleSampler, wr / tile2 + 0.31, grx / tile2, gry / tile2);
	float4 r3 = Texture2DSampleGrad(Ripple, RippleSampler, wn / tile3 + 0.57, gnx / tile3, gny / tile3);
	float4 r4 = Texture2DSampleGrad(Ripple, RippleSampler, w13 / tile4 + 0.83, g13x / tile4, g13y / tile4);
	float4 r5 = Texture2DSampleGrad(Ripple, RippleSampler, w13 / tile5 + 0.19, g13x / tile5, g13y / tile5);
	float4 r6 = Texture2DSampleGrad(Ripple, RippleSampler, wp / tile6 + 0.43, gx / tile6, gy / tile6);
	// 节奏×3600 都是整数：Time 每小时回绕一次时圈不跳
	ripple += (r1.gb * 2.0 - 1.0) * Fn.Ring(r1, Time * 1.6, saturate(rainHere * 3.0));
	ripple += Fn.Unrot(r2.gb * 2.0 - 1.0) * Fn.Ring(r2, Time * 1.85 + 0.3, saturate((rainHere - 0.15) * 3.0));
	ripple += Fn.Rot(r3.gb * 2.0 - 1.0) * Fn.Ring(r3, Time * 1.35 + 0.6, saturate((rainHere - 0.3) * 3.0));
	ripple += Fn.Unrot13(r4.gb * 2.0 - 1.0) * Fn.Ring(r4, Time * 2.35 + 0.8, saturate((rainHere - 0.05) * 3.0));
	ripple += Fn.Unrot13(r5.gb * 2.0 - 1.0) * Fn.Ring(r5, Time * 1.15 + 0.1, saturate((rainHere - 0.45) * 3.0));
	ripple += (r6.gb * 2.0 - 1.0) * Fn.Ring(r6, Time * 2.1 + 0.45, saturate((rainHere - 0.6) * 3.0));
	ripple *= 0.5 * saturate(1.0 - dist / 6000.0);
}

// ---- 7. 输出 ----
// 颜色：湿=原底色乘一个小于 1 的系数(贴花出黑色、不透明度=1-系数)，水坑更深并带一点浑浊的底色，雪盖在最上面
float darken = 1.0 - 0.36 * wet - 0.12 * soak * (1.0 - puddleA);
darken = lerp(darken, 0.40, puddleA * (0.55 + 0.45 * puddleDeep));
float3 puddleTint = float3(0.030, 0.029, 0.026) * puddleA * puddleDeep;
float snowShade = smoothstep(0.15, 0.75, sd1.b * 0.55 + sd2.b * 0.15 + snowNoise * 0.30);   // 凹处偏暗偏蓝
float3 snowColor = lerp(float3(0.73, 0.78, 0.86), float3(0.87, 0.88, 0.90), snowShade);
// 压实的雪：坑里照不到多少天光，发暗发蓝(阴天没有影子，脚印主要靠这个看出来)；坑沿外面一圈略亮
snowColor = snowColor * lerp(float3(1.0, 1.0, 1.0), float3(0.56, 0.65, 0.80), imprint) + 0.05 * imprintRim;
float colorA = 1.0 - darken * (1.0 - snowA);
float3 colorPre = snowColor * snowA + puddleTint * (1.0 - snowA);
float4 ColorOut = float4(colorPre / max(colorA, 1.0e-3), colorA);
if (Debug > 0.5) ColorOut = float4(exposure, slopeOk, terrainness, 1.0);

// 法线。贴花的法线是"按不透明度和材质法线混合"。雪给一个朝着起伏方向歪的法线：混合之后=材质自己的法线+雪的起伏。
// 基准用 nb：地形上是平滑法线，可以多盖一点(0.7)；别处是深度重建的(一个三角形一个朝向)，不透明度压在 0.4，免得露出面片。
// 水坑是平的，整个换成朝上+涟漪。水膜不动法线。
float3 bump = float3(snowSlope, 0.0);
bump -= nb * dot(nb, bump);
float bumpLength = length(bump);
float snowNormalA = lerp(0.4, 0.7, terrainness) * snowA * saturate(bumpLength * 3.0);
float3 snowNormal = normalize(bump * (1.5 / max(bumpLength, 1.0e-4)) * saturate(bumpLength) + nb * 0.35);
float3 puddleNormal = normalize(float3(ripple, 1.0));
float normalA = max(puddleA, snowNormalA);
NormalOut = float4(normalize(lerp(snowNormal, puddleNormal, puddleA / max(puddleA + snowNormalA, 1.0e-4))), normalA);

// 粗糙度/高光：水膜 -> 水坑 -> 雪，一层盖一层
float filmA = lerp(0.5, 0.8, Puddle) * wet;            // 雨越大，没积水的地方(坡面)水膜也越厚越亮
float filmPart = filmA * (1.0 - puddleA) * (1.0 - snowA);
float puddlePart = puddleA * (1.0 - snowA);
float roughA = filmPart + puddlePart + snowA;
float snowRough = lerp(lerp(0.60, 0.80, sd1.b), 0.18, glint) - 0.18 * imprint;
float roughPre = 0.10 * filmPart + 0.035 * puddlePart + snowRough * snowA;
float specPre = 0.27 * filmPart + 0.14 * puddlePart + 0.35 * snowA;
RoughOut = float4(roughPre / max(roughA, 1.0e-3), specPre / max(roughA, 1.0e-3), 0.0, roughA);

return ColorOut;
