// 路网：几何 + 编辑操作 + 高度剖面 + 导出 + 校验(纯逻辑，无DOM)。导出格式见 Source/Basic/map/roadnet_file.md。
// 依赖 model.js(索引/警告)。几何函数都按"网"(net={nodes,roads})写，独立线路(transit.js)共用。
//
// 模型(source)：
//   version: 3
//   nodes: [{id, x, y, z, extern?, signal?}]          用户节点(路口/端点)，z=节点高度(element,10m)，extern=城外连接点(必须在地图边界上)；
//                                                     signal=false：这个路口不放红绿灯(只对连着3条及以上路的路口有意义，缺省=放)
//   roads: [{id, a, b, ctrl:[x,y]|null, type, asset, lanes:[6], name, tree, lamp}]   tree/lamp=行道树/路灯tag字符串，''或缺省=没有
//          type: ground平地 / hug贴合地形 / mouth隧道口 / tunnel隧道 / bridge桥；ctrl是二次Bezier控制点(null=直线)
//          路面高度由头尾节点的z决定：相同走直线(平路)，不同走扁S形(两端水平、1/3长度处的控制点)；hug则跟随地形，头尾按节点z做偏移。
//          mouth用平地的路面资产但要给地形开口；tunnel用隧道资产；bridge放桥墩。
//   lots:  见lots.js
//   greens: 见greens.js(绿化区多边形，可连道路)
//   transit: 见transit.js(独立线路：火车铁轨/飞机航线 + 线路环)
// 一条用户road在导出时展开成Core Road("piece")：除hug(每1单位一段，跟随地形)外一对一。
// 坐标：element单位(10m)，+Y向南。
(function (root) {
	const ME = root.ME = root.ME || {};

	const nodeOf = ME.nodeOf, roadOf = ME.roadOf, roadsAt = ME.roadsAt, nodeDegree = ME.nodeDegree, W = ME.W;

	const LANE_WIDTH = 0.5;
	const MAX_SLOPE = 0.25;          // 扁S坡最大坡度(每单位水平长度的高度变化)，超过就警告
	const CORNER_MIN_BEND = 5 * Math.PI / 180; // 度数2节点的拐弯超过这个角度才导成路口
	const HUG_STEP = 1;             // 贴地形爬升采样间距
	const HUG_LEVEL_RATIO = 0.25;   // 贴合段接非hug路的那一端，最后这么大比例的路长缓入到水平(两端各自算)
	const NODE_EPS = 0.05;          // 判断"就在节点上"的距离
	const SAME_LEVEL = 0.25;        // 交叉时两条路高度差小于这个才算同一层，才建路口

	// 车道资产(road.asset)：资产名，资产文件是 <asset>_<车道类型id>(隧道内加_t、桥上加_b)，目前游戏里只有 default。
	const DEFAULT_ASSET = 'default';

	// 车道类型(road.lanes = 右车行,右停车,右人行,左车行,左停车,左人行)：default 资产支持每侧车行 0~3、停车 0/1、人行 0/1(有停车道的一侧
	// 必须有车行道，两侧至少一侧有车行道，共 192 种，见 Tools/Internal/RoadUnit/make_road_units.py)；为了下拉不太长，编辑器只列两侧都有
	// 人行道的 48 种(没有人行道的版本只给游戏里的开口用)。每个类型都有对应的 default_<id> 资产、_t隧道资产、_b桥梁资产和"无人行道"资产。
	// 方向：车道数组的前三项是道路正向(起点a→终点b)那一侧，后三项是反向(b→a)那一侧；名字里的"左x右y"是道路从下往上走(屏幕上)时左边/右边的车行道数，所以 右y=lanes[0](a→b)、左x=lanes[3](b→a)；
	// 车行道只在某一侧时就是单行道，通行方向由哪一侧有车行道决定(forward=a→b的车道数，backward=b→a的车道数)。
	// 排序：原来的 6 种排在最前(下标不变，0=默认的双向2车道)，其余先双向后单行、车道数从少到多。
	const LANE_PRESETS = (() => {
		const sides = [];
		for (let d = 0; d <= 3; d++) for (let p = 0; p <= 1; p++) if (!(d === 0 && p === 1)) sides.push([d, p, 1]);
		const all = [];
		for (const a of sides) for (const b of sides) if (a[0] > 0 || b[0] > 0) all.push(a.concat(b));
		const sideText = (r, l, word) => (r && l ? word + '两侧' : r ? word + '右侧' : l ? word + '左侧' : '无' + word);
		const nameOf = (lanes) => {
			const f = lanes[0], b = lanes[3];
			const head = f && b ? `双向${f + b}车道(左${b}右${f})` : `单向${f + b}车道(${f ? 'a→b' : 'b→a'}，左${b}右${f})`;
			return `${head} ${sideText(lanes[1], lanes[4], '停车')}`;
		};
		const first = ['1_0_1_1_0_1', '2_0_1_1_0_1', '1_0_1_2_0_1', '2_0_1_2_0_1', '2_0_1_0_0_1', '0_0_1_2_0_1'];
		const key = (l) => [(l[0] && l[3]) ? 0 : 1, l[0] + l[3], l[3], l[0], l[1] + l[4], l[4], l[1]];
		const rest = all.filter((l) => !first.includes(l.join('_'))).sort((x, y) => {
			const a = key(x), b = key(y);
			for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return a[i] - b[i];
			return 0;
		});
		return first.map((id) => id.split('_').map(Number)).concat(rest)
			.map((lanes) => ({ id: lanes.join('_'), name: nameOf(lanes), lanes, forward: lanes[0], backward: lanes[3] }));
	})();

	function roadWidth(road) {
		let n = 0;
		for (let i = 0; i < 6; i++) n += road.lanes[i];
		return n * LANE_WIDTH;
	}

	// ---------------- 模型 ----------------
	function addNode(model, x, y, extern, z) {
		const node = { id: model.nextId++, x, y, z: z || 0 };
		if (extern) node.extern = true;
		model.nodes.push(node);
		return node;
	}

	// ---------------- 几何 ----------------
	const lerp = (p, q, t) => [p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t];
	function quadOf(model, road) {
		const a = nodeOf(model, road.a), b = nodeOf(model, road.b);
		return { p0: [a.x, a.y], c: road.ctrl ? [road.ctrl[0], road.ctrl[1]] : null, p1: [b.x, b.y] };
	}
	function evalQuad(q, t) {
		if (!q.c) return lerp(q.p0, q.p1, t);
		const u = 1 - t;
		return [u * u * q.p0[0] + 2 * u * t * q.c[0] + t * t * q.p1[0], u * u * q.p0[1] + 2 * u * t * q.c[1] + t * t * q.p1[1]];
	}
	function splitQuad(q, t) {
		if (!q.c) { const m = lerp(q.p0, q.p1, t); return [{ p0: q.p0, c: null, p1: m }, { p0: m, c: null, p1: q.p1 }]; }
		const q0 = lerp(q.p0, q.c, t), q1 = lerp(q.c, q.p1, t), m = lerp(q0, q1, t);
		return [{ p0: q.p0, c: q0, p1: m }, { p0: m, c: q1, p1: q.p1 }];
	}
	function subQuad(q, t0, t1) {
		const left = splitQuad(q, t1)[0];
		if (t0 <= 1e-9) return left;
		return splitQuad(left, t0 / t1)[1];
	}
	// 采样折线：[{x,y,t,s}]，s是累计弧长。
	function polyline(q) {
		const chord = Math.hypot(q.p1[0] - q.p0[0], q.p1[1] - q.p0[1]);
		const n = q.c ? Math.max(24, Math.ceil(chord * 6)) : 1;
		const points = [];
		let s = 0;
		for (let i = 0; i <= n; i++) {
			const t = i / n;
			const p = evalQuad(q, t);
			if (i > 0) s += Math.hypot(p[0] - points[i - 1].x, p[1] - points[i - 1].y);
			points.push({ x: p[0], y: p[1], t, s });
		}
		return points;
	}
	function tAtS(poly, s) {
		const total = poly[poly.length - 1].s;
		if (s <= 0) return 0;
		if (s >= total) return 1;
		let lo = 0, hi = poly.length - 1;
		while (hi - lo > 1) { const mid = (lo + hi) >> 1; if (poly[mid].s <= s) lo = mid; else hi = mid; }
		const span = poly[hi].s - poly[lo].s;
		const f = span > 1e-12 ? (s - poly[lo].s) / span : 0;
		return poly[lo].t + (poly[hi].t - poly[lo].t) * f;
	}
	// 一条路的几何缓存(按road对象)：{q, poly, len, x0,y0,x1,y1(包围盒)}。端点/控制点坐标变了自动重算，所以拖动时也是对的。
	// 拾取、吸附、绘制、校验都反复要用采样折线，不缓存的话每次鼠标移动都要给每条路重新采样。
	const GEOM = new WeakMap();
	function roadGeom(net, road) {
		const a = nodeOf(net, road.a), b = nodeOf(net, road.b);
		if (!a || !b) return null;
		const c = road.ctrl, cx = c ? c[0] : NaN, cy = c ? c[1] : NaN;
		let g = GEOM.get(road);
		if (g && g.ax === a.x && g.ay === a.y && g.bx === b.x && g.by === b.y && (g.cx === cx || (g.cx !== g.cx && cx !== cx)) && (g.cy === cy || (g.cy !== g.cy && cy !== cy))) return g;
		const q = { p0: [a.x, a.y], c: c ? [c[0], c[1]] : null, p1: [b.x, b.y] };
		const poly = polyline(q);
		let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
		for (const p of poly) { if (p.x < x0) x0 = p.x; if (p.x > x1) x1 = p.x; if (p.y < y0) y0 = p.y; if (p.y > y1) y1 = p.y; }
		g = { ax: a.x, ay: a.y, bx: b.x, by: b.y, cx, cy, q, poly, len: poly[poly.length - 1].s, x0, y0, x1, y1 };
		GEOM.set(road, g);
		return g;
	}
	function roadLength(model, road) { return roadGeom(model, road).len; }

	// 路口面：节点上每条路的路面带在节点处是平头截断的，几条路宽度不同、夹角又小于180度时，交接处内侧会空出一个缺口
	// (游戏里那里是路口网格)。把每条路在节点处的两个路边端点(节点±法线×半宽)和节点本身取凸包，当成路口面补上。
	// 节点上少于2条路、或凸包面积≈0(两条路正好一直线、等宽)返回null。accept(road)筛路(可省)。返回 {pts:[[x,y]...], road(最宽的那条)}。
	function junctionHull(net, node, accept) {
		const pts = [[node.x, node.y]];
		let widest = null, arms = 0;
		for (const r of roadsAt(net, node.id)) {
			if (r.a === r.b || (accept && !accept(r))) continue;
			const q = quadOf(net, r);
			const toward = r.a === node.id ? (q.c || q.p1) : (q.c || q.p0);
			const dx = toward[0] - node.x, dy = toward[1] - node.y, len = Math.hypot(dx, dy);
			if (len < 1e-9) continue;
			const hw = roadWidth(r) / 2, nx = -dy / len * hw, ny = dx / len * hw;
			pts.push([node.x + nx, node.y + ny], [node.x - nx, node.y - ny]);
			if (!widest || roadWidth(r) > roadWidth(widest)) widest = r;
			arms++;
		}
		if (arms < 2) return null;
		// 凸包(单调链)
		pts.sort((a, b) => a[0] - b[0] || a[1] - b[1]);
		const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
		const lower = [], upper = [];
		for (const p of pts) { while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], p) <= 1e-12) lower.pop(); lower.push(p); }
		for (let i = pts.length - 1; i >= 0; i--) { const p = pts[i]; while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], p) <= 1e-12) upper.pop(); upper.push(p); }
		const hull = lower.slice(0, -1).concat(upper.slice(0, -1));
		if (hull.length < 3) return null;
		let area = 0;
		for (let i = 0; i < hull.length; i++) { const a = hull[i], b = hull[(i + 1) % hull.length]; area += a[0] * b[1] - b[0] * a[1]; }
		return Math.abs(area) / 2 < 1e-6 ? null : { pts: hull, road: widest };
	}

	// 路口外侧的"补角"。路面带只画到节点(平头)，拐弯的外侧会缺一个楔形(游戏里的路口会把它补上)：
	// 把节点上的路按离开方向的角度排序，相邻两条夹角大于180度的那一侧，两条路的路边线各自往回延长到相交，
	// 和节点围成一个四边形(交点离得太远=夹角太尖，只补三角形)。accept(road)筛路(可省)。返回 [{pts:[[x,y]...], road}]。
	function junctionKites(net, node, accept) {
		const arms = [];
		for (const r of roadsAt(net, node.id)) {
			if (r.a === r.b || (accept && !accept(r))) continue;
			const q = quadOf(net, r);
			const toward = r.a === node.id ? (q.c || q.p1) : (q.c || q.p0);
			const dx = toward[0] - node.x, dy = toward[1] - node.y, len = Math.hypot(dx, dy);
			if (len < 1e-9) continue;
			arms.push({ road: r, d: [dx / len, dy / len], hw: roadWidth(r) / 2, ang: Math.atan2(dy, dx) });
		}
		if (arms.length < 2) return [];
		arms.sort((a, b) => a.ang - b.ang);
		const out = [];
		for (let i = 0; i < arms.length; i++) {
			const A = arms[i], B = arms[(i + 1) % arms.length];
			let phi = B.ang - A.ang;
			if (phi <= 0) phi += Math.PI * 2;
			if (phi <= Math.PI + 1e-3) continue;
			// A朝B这一侧的路边线起点P、B朝A这一侧的路边线起点Q；两条边线往回延长的交点M。
			const P = [node.x - A.d[1] * A.hw, node.y + A.d[0] * A.hw], Q = [node.x + B.d[1] * B.hw, node.y - B.d[0] * B.hw];
			const det = A.d[0] * B.d[1] - A.d[1] * B.d[0];
			let M = null;
			if (Math.abs(det) > 1e-6) {
				const t = ((Q[0] - P[0]) * B.d[1] - (Q[1] - P[1]) * B.d[0]) / det;
				M = [P[0] + A.d[0] * t, P[1] + A.d[1] * t];
				if (Math.hypot(M[0] - node.x, M[1] - node.y) > 4 * Math.max(A.hw, B.hw)) M = null;
			}
			out.push({ pts: M ? [[node.x, node.y], P, M, Q] : [[node.x, node.y], P, Q], road: A.road });
		}
		return out;
	}

	// 点到road的最近点：{t, dist, x, y}
	function nearestOnRoad(model, road, x, y) {
		const poly = roadGeom(model, road).poly;
		let best = { dist: Infinity };
		for (let i = 0; i + 1 < poly.length; i++) {
			const a = poly[i], b = poly[i + 1];
			const dx = b.x - a.x, dy = b.y - a.y;
			const len2 = dx * dx + dy * dy;
			let f = len2 > 1e-12 ? ((x - a.x) * dx + (y - a.y) * dy) / len2 : 0;
			f = Math.max(0, Math.min(1, f));
			const px = a.x + dx * f, py = a.y + dy * f;
			const dist = Math.hypot(x - px, y - py);
			if (dist < best.dist) best = { dist, x: px, y: py, t: a.t + (b.t - a.t) * f };
		}
		return best;
	}
	// 路在参数t处的单位切线(沿a→b方向)；退化返回null。
	function tangentAt(q, t) {
		let dx, dy;
		if (!q.c) { dx = q.p1[0] - q.p0[0]; dy = q.p1[1] - q.p0[1]; }
		else {
			const u = 1 - t;
			dx = 2 * u * (q.c[0] - q.p0[0]) + 2 * t * (q.p1[0] - q.c[0]);
			dy = 2 * u * (q.c[1] - q.p0[1]) + 2 * t * (q.p1[1] - q.c[1]);
		}
		const len = Math.hypot(dx, dy);
		return len < 1e-9 ? null : [dx / len, dy / len];
	}

	// 吸附角度：从已有道路的节点(origin={node:id})或路中间(origin={road:id,t})往外拉新路时，
	// 把朝向(x,y)的射线吸到特殊角度上：直角(垂直于已连道路，两侧都算)；节点上还有平角(沿已连道路的延长线继续直走，kind='straight')。
	// 节点上连了多条路时，取与鼠标方向夹角最小的那个候选。路中间只有直角(沿路走会和原路重叠，没有意义)。
	// 夹角在maxDeg度内才吸附。返回 {point:[x,y], dir:[dx,dy], angle(度), kind:'right'|'straight'}；不适用(节点没连路、鼠标太近、夹角太大)返回null。
	function angleSnapAt(model, origin, x, y, maxDeg) {
		let ox, oy;
		let straight = false; // 平角只对节点起点有效
		const dirs = [];
		if (origin && origin.node !== undefined) {
			const n = nodeOf(model, origin.node);
			if (!n) return null;
			ox = n.x; oy = n.y; straight = true;
			for (const r of roadsAt(model, n.id)) {
				let toward = null;
				if (r.a === n.id) toward = r.ctrl ? r.ctrl : (() => { const b = nodeOf(model, r.b); return [b.x, b.y]; })();
				else if (r.b === n.id) toward = r.ctrl ? r.ctrl : (() => { const a = nodeOf(model, r.a); return [a.x, a.y]; })();
				if (!toward) continue;
				const dx = toward[0] - ox, dy = toward[1] - oy, len = Math.hypot(dx, dy);
				if (len > 1e-9) dirs.push([dx / len, dy / len]);
			}
		} else if (origin && origin.road !== undefined) {
			const r = roadOf(model, origin.road);
			if (!r) return null;
			const q = quadOf(model, r);
			const p = evalQuad(q, origin.t), d = tangentAt(q, origin.t);
			if (!d) return null;
			ox = p[0]; oy = p[1]; dirs.push(d);
		} else return null;
		if (!dirs.length) return null;
		const vx = x - ox, vy = y - oy, vlen = Math.hypot(vx, vy);
		if (vlen < 0.05) return null;
		let best = null;
		const consider = (px, py, kind) => {
			const dot = (vx * px + vy * py) / vlen;
			const ang = Math.acos(Math.max(-1, Math.min(1, dot))) * 180 / Math.PI;
			if (!best || ang < best.angle) best = { angle: ang, dir: [px, py], kind };
		};
		for (const d of dirs) {
			consider(-d[1], d[0], 'right'); consider(d[1], -d[0], 'right');
			if (straight) consider(-d[0], -d[1], 'straight'); // d指向已连道路那一侧，延长线是反方向
		}
		if (best.angle > maxDeg) return null;
		const along = vx * best.dir[0] + vy * best.dir[1];
		return { point: [ox + best.dir[0] * along, oy + best.dir[1] * along], dir: best.dir, origin: [ox, oy], angle: best.angle, kind: best.kind };
	}
	function pickNode(model, x, y, radius) {
		let best = null, bestD = radius;
		for (const n of model.nodes) { const d = Math.hypot(n.x - x, n.y - y); if (d <= bestD) { best = n; bestD = d; } }
		return best;
	}
	function pickRoad(model, x, y, radius) {
		let best = null;
		for (const r of model.roads) {
			const g = roadGeom(model, r);
			if (!g || x < g.x0 - radius || x > g.x1 + radius || y < g.y0 - radius || y > g.y1 + radius) continue;
			const hit = nearestOnRoad(model, r, x, y);
			if (hit.dist <= radius && (!best || hit.dist < best.dist)) best = { road: r, t: hit.t, dist: hit.dist, x: hit.x, y: hit.y };
		}
		return best;
	}

	// ---------------- 高度剖面 ----------------
	const smooth = (u) => u * u * (3 - 2 * u);
	// t(二次Bezier参数)对应的弧长比例。
	function sFrac(poly, t) {
		const L = poly[poly.length - 1].s;
		if (L <= 0) return 0;
		for (let i = 0; i + 1 < poly.length; i++) {
			if (t <= poly[i + 1].t) { const f = (t - poly[i].t) / Math.max(1e-12, poly[i + 1].t - poly[i].t); return (poly[i].s + (poly[i + 1].s - poly[i].s) * f) / L; }
		}
		return 1;
	}
	// road的高度剖面z(t)：
	//  - hug：地形高度 + 头尾偏移(节点z - 该处地形高度)按弧长线性过渡，所以紧贴地形又正好接上两端节点；
	//  - 其它：头尾节点z相同走平，不同走扁S：z0 + (z1-z0)*smooth(t)(导出的三次Bezier控制点正好是这条曲线)。
	function profileOf(model, road, ctx) {
		const a = nodeOf(model, road.a), b = nodeOf(model, road.b);
		const z0 = a.z || 0, z1 = b.z || 0;
		if (road.type !== 'hug') return (t) => z0 + (z1 - z0) * smooth(Math.max(0, Math.min(1, t)));
		const q = quadOf(model, road);
		const poly = polyline(q);
		const e0 = z0 - ctx.height(a.x, a.y), e1 = z1 - ctx.height(b.x, b.y);
		return (t) => { const p = evalQuad(q, t); return ctx.height(p[0], p[1]) + e0 + (e1 - e0) * sFrac(poly, t); };
	}
	function zAt(model, road, ctx, t) { return profileOf(model, road, ctx)(t); }

	// ---------------- 编辑操作 ----------------
	function canSplit(road) { return road.type === 'ground' || road.type === 'hug' || road.type === 'fit'; }

	// 在road的t处切开，返回新节点(已存在的端点/近端点直接返回对应节点)。隧道/桥不能从中间切，返回null。
	function splitRoadAt(model, roadId, t, existingNodeId, ctx) {
		const road = roadOf(model, roadId);
		const q = quadOf(model, road);
		const p = evalQuad(q, t);
		const a = nodeOf(model, road.a), b = nodeOf(model, road.b);
		if (Math.hypot(p[0] - a.x, p[1] - a.y) < NODE_EPS) return a;
		if (Math.hypot(p[0] - b.x, p[1] - b.y) < NODE_EPS) return b;
		if (!canSplit(road)) return null;
		const node = existingNodeId ? nodeOf(model, existingNodeId) : addNode(model, p[0], p[1], false, zAt(model, road, ctx || { height: () => 0 }, t));
		const [left, right] = splitQuad(q, t);
		const second = Object.assign({}, road, { id: model.nextId++, a: node.id, b: road.b, ctrl: right.c ? [right.c[0], right.c[1]] : null, lanes: road.lanes.slice() });
		road.b = node.id;
		road.ctrl = left.c ? [left.c[0], left.c[1]] : null;
		model.roads.push(second);
		if (ME.remapBusStops) ME.remapBusStops(model, road.id, t, second.id); // 公交站跟着落到后半段
		if (ME.remapLotAnchors) ME.remapLotAnchors(model, road.id, t, second.id, node.id); // 挂在这条路中间的地块基准点跟着换算
		return node;
	}

	// 两条折线的第一个交点(按poly1上的s最小)。忽略离两条路任一端点 < NODE_EPS 的交点。
	function polyCross(p1, p2, endpoints) {
		let best = null;
		for (let i = 0; i + 1 < p1.length; i++) {
			for (let j = 0; j + 1 < p2.length; j++) {
				const a = p1[i], b = p1[i + 1], c = p2[j], d = p2[j + 1];
				const r = [b.x - a.x, b.y - a.y], s = [d.x - c.x, d.y - c.y];
				const den = r[0] * s[1] - r[1] * s[0];
				if (Math.abs(den) < 1e-12) continue;
				const u = ((c.x - a.x) * s[1] - (c.y - a.y) * s[0]) / den;
				const v = ((c.x - a.x) * r[1] - (c.y - a.y) * r[0]) / den;
				if (u < 0 || u > 1 || v < 0 || v > 1) continue;
				const x = a.x + r[0] * u, y = a.y + r[1] * u;
				if (endpoints.some((e) => Math.hypot(e[0] - x, e[1] - y) < NODE_EPS)) continue;
				const t1 = a.t + (b.t - a.t) * u, t2 = c.t + (d.t - c.t) * v;
				if (!best || t1 < best.t1) best = { x, y, t1, t2 };
			}
		}
		return best;
	}

	// 找road和别的road之间需要建路口的第一个交点(两条都是ground/hug且同一高度)，没有返回null。
	function findJunctionCrossing(model, road, ctx) {
		const q = quadOf(model, road);
		const poly = polyline(q);
		const ends = [q.p0, q.p1];
		let best = null;
		for (const other of model.roads) {
			if (other.id === road.id) continue;
			if (!canSplit(other) && !canSplit(road)) continue;
			const oq = quadOf(model, other);
			const cross = polyCross(poly, polyline(oq), ends.concat([oq.p0, oq.p1]));
			if (!cross) continue;
			if (!canSplit(road) || !canSplit(other)) continue;
			const z1 = zAt(model, road, ctx, cross.t1), z2 = zAt(model, other, ctx, cross.t2);
			if (Math.abs(z1 - z2) >= SAME_LEVEL) continue;
			if (!best || cross.t1 < best.t1) best = Object.assign({ other: other.id, z: (z1 + z2) / 2 }, cross);
		}
		return best;
	}

	// 把一个端点引用解析成节点：{node:id} | {road:id,t} | {x,y}。
	function resolveEnd(model, ref, ctx) {
		if (ref.node !== undefined) return nodeOf(model, ref.node);
		if (ref.road !== undefined) return splitRoadAt(model, ref.road, ref.t, undefined, ctx);
				return addNode(model, ref.x, ref.y, ref.extern, ref.z);
	}

	// 新建一条路。spec: {a, b, ctrl, type, lanes, name}，a/b是端点引用：{node:id}(用已有节点，保持它的高度) | {road:id,t}(切开那条路，新节点高度取路在该处的高度)
		// | {x,y,z?,extern?}(新建节点，z=节点高度)。路面高度由头尾节点的z决定。返回 {road, error?}。
	// 自动处理：吸附(由引用表达)、T口(引用{road,t}会切开那条路)、与同层路的十字交叉(切开两条路并共用新节点)。
	function addRoad(model, spec, ctx) {
		ctx = ctx || { height: () => 0 };
		const a = resolveEnd(model, spec.a, ctx);
		const b = resolveEnd(model, spec.b, ctx);
		if (!a || !b) return { error: '隧道/桥不能从中间接路，请接在两端的节点上' };
		if (a.id === b.id) return { error: '起点和终点相同' };
		const road = {
			id: model.nextId++, a: a.id, b: b.id,
			ctrl: spec.ctrl ? [spec.ctrl[0], spec.ctrl[1]] : null,
			type: spec.type || 'ground',
			asset: spec.asset || DEFAULT_ASSET,
			lanes: (spec.lanes || LANE_PRESETS[0].lanes).slice(),
			name: spec.name || '',
			tree: spec.tree || '', lamp: spec.lamp || '',   // 行道树/路灯tag(''=没有)，游戏侧roadnet_file按tag选资产
		};
		// (路面高度来自头尾节点z)
		model.roads.push(road);
		if (!road.name) road.name = '路' + road.id;
		// 新路穿过已有节点(正好经过别的路的端点/路口)：在该节点处切开，让那里成为路口。
		const pieces = [road];
		let tail = road;
		for (let guard = 0; guard < 256 && canSplit(tail); guard++) {
			const q = quadOf(model, tail);
			let best = null;
			const zOfTail = profileOf(model, tail, ctx);
						for (const n of model.nodes) {
							if (n.id === tail.a || n.id === tail.b) continue;
							const hit = nearestOnRoad(model, tail, n.x, n.y);
							if (hit.dist < 0.08 && hit.t > 0.001 && hit.t < 0.999 && Math.abs(zOfTail(hit.t) - (n.z || 0)) < SAME_LEVEL && (!best || hit.t < best.t)) best = { node: n, t: hit.t };
						}
			if (!best) break;
			const before = model.roads.length;
			splitRoadAt(model, tail.id, best.t, best.node.id);
			if (model.roads.length === before) break;
			tail = model.roads[model.roads.length - 1];
			pieces.push(tail);
			void q;
		}
		// 十字交叉：对每一段反复找第一个交点，切开这一段和被穿过的路，直到没有。
		for (const piece of pieces) {
			let guard = 0;
			let current = piece;
			while (guard++ < 64) {
				const cross = findJunctionCrossing(model, current, ctx);
				if (!cross) break;
				const node = addNode(model, cross.x, cross.y, false, cross.z);
				splitRoadAt(model, cross.other, cross.t2, node.id);
				// 切这一段：current保留前半段，后半段(新road)继续找交点。
				const before = model.roads.length;
				splitRoadAt(model, current.id, cross.t1, node.id);
				if (model.roads.length === before) break;
				current = model.roads[model.roads.length - 1];
			}
		}
		return { road, endNode: b.id };
	}

	function deleteRoad(model, roadId) {
		if (ME.releaseLotAnchors) ME.releaseLotAnchors(model, new Set([roadId]));   // 挂在这条路中间的地块基准点原地变成节点
		model.roads = model.roads.filter((r) => r.id !== roadId);
		cleanup(model);
	}
	// 清理：删掉没有路连着的孤立节点(extern保留；地块的基准节点也保留)，以及基准点已不存在的地块。
	function cleanup(model) {
		const used = new Set();
		for (const r of model.roads) { used.add(r.a); used.add(r.b); }
		// 地块的基准点：节点id，或 {road, t}(路中间的点，见 lots.js)。
		for (const l of model.lots) for (const ref of [l.a, l.b]) if (typeof ref !== 'object') used.add(ref);
		model.nodes = model.nodes.filter((n) => used.has(n.id) || n.extern);
		const ids = new Set(model.nodes.map((n) => n.id)), roadIds = new Set(model.roads.map((r) => r.id));
		const alive = (ref) => (ref !== null && typeof ref === 'object' ? roadIds.has(ref.road) : ids.has(ref));
		model.lots = model.lots.filter((l) => alive(l.a) && alive(l.b));
		// 红绿灯开关只对连着3条及以上路的路口有意义：度数降下来就清掉。
		for (const n of model.nodes) if (n.signal === false && nodeDegree(model, n.id) < 3) delete n.signal;
		if (ME.cleanupBusLines) ME.cleanupBusLines(model);
	}
	function deleteNode(model, nodeId) {
		if (ME.releaseLotAnchors) ME.releaseLotAnchors(model, new Set(roadsAt(model, nodeId).map((r) => r.id)));
		model.roads = model.roads.filter((r) => r.a !== nodeId && r.b !== nodeId);
		model.lots = model.lots.filter((l) => l.a !== nodeId && l.b !== nodeId);
		model.nodes = model.nodes.filter((n) => n.id !== nodeId);
		cleanup(model);
	}
	// 城外连接点(extern)移动时贴到最近的地图边界上(model.mapW/mapH)。
	function snapToEdge(model, x, y) {
		const W = model.mapW, H = model.mapH;
		if (!(W > 0 && H > 0)) return [x, y];
		x = Math.max(0, Math.min(W, x)); y = Math.max(0, Math.min(H, y));
		const d = [x, y, W - x, H - y], k = d.indexOf(Math.min(...d));
		return k === 0 ? [0, y] : k === 1 ? [x, 0] : k === 2 ? [W, y] : [x, H];
	}
	// 移动节点(net={nodes,roads}：路网传model，独立线路传transitView)。城外连接点贴回地图边界；连着的路的控制点跟着移动一半，避免曲线形状突变。
	function moveNetNode(net, bounds, nodeId, x, y) {
		const n = nodeOf(net, nodeId);
		if (!n) return;
		if (n.extern) [x, y] = snapToEdge(bounds, x, y);
		const dx = x - n.x, dy = y - n.y;
		n.x = x; n.y = y;
		for (const r of roadsAt(net, nodeId)) if (r.ctrl) r.ctrl = [r.ctrl[0] + dx / 2, r.ctrl[1] + dy / 2];
	}
	function moveNode(model, nodeId, x, y) { moveNetNode(model, model, nodeId, x, y); }

	// ---------------- 导出(展开成Core的Road) ----------------
	// 把sub曲线[t0,t1]做成一条piece的控制点。z0/z1端点高度，sl0/sl1端点坡度(每单位水平长度的z变化)。
	function makeControls(sub, z0, z1, sl0, sl1, length) {
		const flat = Math.abs(z0 - z1) < 1e-6 && Math.abs(sl0) < 1e-9 && Math.abs(sl1) < 1e-9;
		if (flat) return sub.c ? [[sub.c[0], sub.c[1], z0, 1]] : [];
		let c1, c2;
		if (sub.c) {
			c1 = [sub.p0[0] + (2 / 3) * (sub.c[0] - sub.p0[0]), sub.p0[1] + (2 / 3) * (sub.c[1] - sub.p0[1])];
			c2 = [sub.p1[0] + (2 / 3) * (sub.c[0] - sub.p1[0]), sub.p1[1] + (2 / 3) * (sub.c[1] - sub.p1[1])];
		} else {
			c1 = lerp(sub.p0, sub.p1, 1 / 3);
			c2 = lerp(sub.p0, sub.p1, 2 / 3);
		}
		return [[c1[0], c1[1], z0 + sl0 * length / 3, 1], [c2[0], c2[1], z1 - sl1 * length / 3, 1]];
	}

	// 单调三次(PCHIP)斜率，防止爬升段上下过冲。
	function pchipSlopes(ss, zs) {
		const n = ss.length;
		const d = [];
		for (let i = 0; i + 1 < n; i++) d.push((zs[i + 1] - zs[i]) / Math.max(1e-9, ss[i + 1] - ss[i]));
		const m = new Array(n).fill(0);
		if (n === 2) { m[0] = m[1] = d[0]; return m; }
		for (let i = 1; i + 1 < n; i++) m[i] = d[i - 1] * d[i] <= 0 ? 0 : 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]);
		m[0] = d[0]; m[n - 1] = d[n - 2];
		if (m[0] * d[0] <= 0) m[0] = 0;
		if (m[n - 1] * d[n - 2] <= 0) m[n - 1] = 0;
		return m;
	}

	// 展开一条用户road：返回 [{t0,t1,z0,z1,sl0,sl1,kind}]。
	// 除hug外一对一：头尾节点z相同走平、不同走扁S(sl0/sl1=0表示两端水平)；hug按地形每HUG_STEP一段，坡度用PCHIP保证不过冲。
	function planPieces(model, road, ctx) {
		const q = quadOf(model, road);
		const a = nodeOf(model, road.a), b = nodeOf(model, road.b);
		const z0 = a.z || 0, z1 = b.z || 0;
		if (road.type !== 'hug') return [{ t0: 0, t1: 1, z0, z1, sl0: 0, sl1: 0, kind: road.type }];
		const poly = polyline(q);
		const L = poly[poly.length - 1].s;
		const zOf = profileOf(model, road, ctx);
		const count = Math.max(1, Math.ceil(L / HUG_STEP));
		const ss = [], ts = [], zs = [];
		let maxZ = 0;
		for (let i = 0; i <= count; i++) {
			const s = L * i / count, t = tAtS(poly, s);
			const z = zOf(t);
			ss.push(s); ts.push(t); zs.push(z); maxZ = Math.max(maxZ, Math.abs(z));
		}
		if (maxZ < 0.02) return [{ t0: 0, t1: 1, z0: 0, z1: 0, sl0: 0, sl1: 0, kind: 'ground' }];
		// 连着非hug路(mouth/tunnel/ground/bridge，它们的端点都是水平的)的那一端：最后HUG_LEVEL_RATIO(1/4)路长内
		// 用smoothstep从"贴地形的高度"缓入到端点高度，终点斜率为0，和后面的平路接上不留折角。
		const levelEnd = (nodeId) => roadsAt(model, nodeId).some((r) => r.id !== road.id && r.type !== 'hug');
		const ramp = L * HUG_LEVEL_RATIO;
		const level0 = levelEnd(road.a), level1 = levelEnd(road.b);
		if (ramp > 1e-9) {
			const zFirst = zs[0], zLast = zs[count];
			for (let i = 0; i <= count; i++) {
				if (level0 && ss[i] < ramp) zs[i] = zFirst + (zs[i] - zFirst) * smooth(ss[i] / ramp);
				if (level1 && L - ss[i] < ramp) zs[i] = zLast + (zs[i] - zLast) * smooth((L - ss[i]) / ramp);
			}
		}
		const m = pchipSlopes(ss, zs);
		if (level0) m[0] = 0;
		if (level1) m[count] = 0;
		const out = [];
		for (let i = 0; i < count; i++) out.push({ t0: ts[i], t1: ts[i + 1], z0: zs[i], z1: zs[i + 1], sl0: m[i], sl1: m[i + 1], kind: 'hug' });
		return out;
	}

	// 桥墩链：连续的桥(经过只连着两条桥的节点)归成一条，按行进顺序排好并标出每段是否要反向，
	// 游戏侧(roadnet_file)据此拼出首尾相接的Connection链。返回 Map(roadId -> {chain, order, reverse})。
	function bridgeChains(model) {
		const degree = new Map();
		for (const r of model.roads) { degree.set(r.a, (degree.get(r.a) || 0) + 1); degree.set(r.b, (degree.get(r.b) || 0) + 1); }
		const byNode = new Map();
		for (const r of model.roads) {
			if (r.type !== 'bridge') continue;
			for (const id of [r.a, r.b]) if (degree.get(id) === 2) { if (!byNode.has(id)) byNode.set(id, []); byNode.get(id).push(r); }
		}
		const visited = new Set();
		const result = new Map();
		let chainId = 0;
		for (const r of model.roads) {
			if (r.type !== 'bridge' || visited.has(r.id)) continue;
			visited.add(r.id);
			const list = [{ road: r, reverse: false }];
			let endNode = r.b;
			for (;;) {
				const next = (byNode.get(endNode) || []).find((x) => !visited.has(x.id));
				if (!next) break;
				visited.add(next.id);
				if (next.a === endNode) { list.push({ road: next, reverse: false }); endNode = next.b; } else { list.push({ road: next, reverse: true }); endNode = next.a; }
			}
			let startNode = r.a;
			for (;;) {
				const prev = (byNode.get(startNode) || []).find((x) => !visited.has(x.id));
				if (!prev) break;
				visited.add(prev.id);
				if (prev.b === startNode) { list.unshift({ road: prev, reverse: false }); startNode = prev.a; } else { list.unshift({ road: prev, reverse: true }); startNode = prev.b; }
			}
			list.forEach((e, order) => result.set(e.road.id, { chain: chainId, order, reverse: e.reverse }));
			chainId++;
		}
		return result;
	}

	// 隧道口(mouth)靠隧道(type=tunnel)那一端要加端墙：返回 {wallFrom, wallTo}(都没有时为空对象)。net={nodes,roads}。
	function mouthWalls(net, road) {
		const out = {};
		if (road.type !== 'mouth') return out;
		const touchesTunnel = (id) => roadsAt(net, id).some((r) => r.type === 'tunnel');
		if (touchesTunnel(road.a)) out.wallFrom = true;
		if (touchesTunnel(road.b)) out.wallTo = true;
		return out;
	}

	// 一条单元(路/线路连线)展开成导出用的段：[{t0,t1,sub(二次Bezier子段),z0,z1,controls(3D控制点),kind}]，见planPieces/makeControls。
	function unitPieces(net, road, ctx) {
		const q = quadOf(net, road);
		return planPieces(net, road, ctx).map((p) => {
			const sub = subQuad(q, p.t0, p.t1);
			const length = polyline(sub).pop().s;
			return { t0: p.t0, t1: p.t1, sub, z0: p.z0, z1: p.z1, controls: makeControls(sub, p.z0, p.z1, p.sl0, p.sl1, length), kind: p.kind };
		});
	}

	// 每条用户road展开成几段：Map(roadId -> 长度=段数的数组)。只有贴合地形(hug)的路要按地形采样，其余都是1段。
	// 界面每次改动都要用它判断地块边界路(要求只有1段)，比跑一遍完整导出便宜得多；exportRoadnet返回的roadPieces是同样的形状(里面是output下标)。
	function roadPieceMap(net, ctx) {
		const out = new Map();
		for (const r of net.roads) out.set(r.id, new Array(r.type === 'hug' ? planPieces(net, r, ctx).length : 1).fill(0));
		return out;
	}

	// 度数2的节点是不是拐角：两条路离开节点的方向夹角小于180度-CORNER_MIN_BEND(约5度)。
	function isCorner(model, nodeId) {
		const dirs = [];
		for (const r of roadsAt(model, nodeId)) {
			const q = quadOf(model, r);
			const from = r.a === nodeId ? q.p0 : q.p1, toward = r.a === nodeId ? (q.c || q.p1) : (q.c || q.p0);
			const dx = toward[0] - from[0], dy = toward[1] - from[1], len = Math.hypot(dx, dy);
			if (len > 1e-9) dirs.push([dx / len, dy / len]);
		}
		if (dirs.length !== 2) return false;
		const cos = dirs[0][0] * dirs[1][0] + dirs[0][1] * dirs[1][1];
		return Math.acos(Math.max(-1, Math.min(1, cos))) < Math.PI - CORNER_MIN_BEND;
	}

	function exportRoadnet(model, terrain) {
		const ctx = { height: terrain ? (x, y) => terrain.sampleHeight(x, y) : () => 0 };
		const warnings = [];
		const nodes = [];
		const roads = [];
		const roadPieces = new Map();   // 用户roadId -> output roads下标数组
		const pieceRanges = new Map();  // 用户roadId -> [{t0,t1}]，和roadPieces一一对应(每段占用户road的Bezier参数区间)
		let internal = 0;

		// 用户节点：类型按度数定，高度就是节点z。
		const degree = new Map();
		for (const r of model.roads) { degree.set(r.a, (degree.get(r.a) || 0) + 1); degree.set(r.b, (degree.get(r.b) || 0) + 1); }
		for (const n of model.nodes) {
			const d = degree.get(n.id) || 0;
			if (d === 0 && !n.extern) continue;
			// 度数2的节点：两条路夹角偏离直线(拐角)才导成路口(才有缩进和路口mesh，避免拐角处两条路重叠)；近似直线的仍是plain(坡段/隧道衔接点)。
			const type = n.extern ? 'extern' : (d === 2 ? (isCorner(model, n.id) ? 'intersection' : 'plain') : 'intersection');
			const out = { id: 'n' + n.id, x: n.x, y: n.y, z: n.z || 0, type };
			// 红绿灯开关：游戏里连着3条及以上路的路口默认有灯，这里只在用户关掉时写 signal:false。
			if (n.signal === false && d >= 3) out.signal = false;
			nodes.push(out);
		}
		const chains = bridgeChains(model);

		for (const r of model.roads) {
			const pieces = unitPieces(model, r, ctx);
			const name = r.name || ('路' + r.id);
			// 隧道口靠隧道(type=tunnel的路)的那一端加端墙，封住隧道资产房顶和地形之间的空洞。
			const walls = mouthWalls(model, r);
			// 内部节点：每段首尾相接，端点用用户节点，中间点新建plain节点。
			const idx = [];
			let prevId = 'n' + r.a;
			for (let i = 0; i < pieces.length; i++) {
				const p = pieces[i];
				const sub = p.sub;
				let toId;
				if (i === pieces.length - 1) toId = 'n' + r.b;
				else {
					toId = 'p' + (internal++);
					nodes.push({ id: toId, x: sub.p1[0], y: sub.p1[1], z: p.z1, type: 'plain' });
				}
				const entry = {
					name, from: prevId, to: toId,
					controls: p.controls,
					asset: r.asset || DEFAULT_ASSET, lanes: r.lanes.slice(), kind: p.kind,
				};
					// 行道树/路灯tag：每个路段都导出(不分路段类型)，空串=这条路不种树/不放灯；游戏只看这里，指定放什么就放什么。
					entry.treeTag = r.tree || ''; entry.lampTag = r.lamp || '';
				if (p.kind === 'mouth') {
					// 隧道口靠隧道的那一端加端墙(写wallFrom/wallTo给游戏侧)，和两端高度无关
					if (i === 0 && walls.wallFrom) entry.wallFrom = true;
					if (i === pieces.length - 1 && walls.wallTo) entry.wallTo = true;
				}
				if (p.kind === 'bridge' && chains.has(r.id)) Object.assign(entry, chains.get(r.id));
				roads.push(entry);
				idx.push(roads.length - 1);
				prevId = toId;
			}
			roadPieces.set(r.id, idx);
			pieceRanges.set(r.id, pieces.map((p) => ({ t0: p.t0, t1: p.t1 })));
		}

		const output = { nodes, roads, lots: [], greens: [] };
		if (ME.exportLots) ME.exportLots(model, terrain, output, roadPieces, warnings);
		if (ME.exportGreens) ME.exportGreens(model, terrain, output, roadPieces, warnings, pieceRanges);
		if (ME.exportTransit) ME.exportTransit(model, terrain, output, warnings);
		if (ME.exportBusLines) ME.exportBusLines(model, output, roadPieces, pieceRanges, warnings);
		for (const w of validate(model, terrain, ctx)) warnings.push(w);
		return { output, warnings, roadPieces };
	}

	// ---------------- 校验(返回警告字符串数组) ----------------
	// 路网(model)和独立线路(transitView)用同一套检查，只是文案前缀不同：
	//  - validateNet：逐段(平地出图/对不上地形/泡水、坡度) + 网内交叉(同层没有路口/净空不足) + 城外连接点不在边界；
	//  - validateCross：两张网之间的交叉(同层/净空不足)，两张网不能共用节点，所以同层交叉一律警告。
	// net = {nodes, roads, label(road)→"路12"/"线路连线12(route_train)", nodeLabel(node), crossHint, checkTerrainHeight(默认true；false=平地不查高度和地形是否对得上)}；bounds = {mapW, mapH}。
	// kind/nodeKind = 警告里引用元素用的类型(界面点警告时据此定位)。
	const ROAD_NET_LABELS = { kind: 'road', nodeKind: 'node', label: (r) => `路${r.id}`, nodeLabel: (n) => `城外连接点${n.id}`, crossHint: '(隧道/桥不能从中间接路)' };
	const boxesApart = (g, h, pad) => g.x1 + pad < h.x0 || h.x1 + pad < g.x0 || g.y1 + pad < h.y0 || h.y1 + pad < g.y0;
	function validate(model, terrain, ctx) {
		ctx = ctx || { height: terrain ? (x, y) => terrain.sampleHeight(x, y) : () => 0 };
		const roads = Object.assign({ nodes: model.nodes, roads: model.roads }, ROAD_NET_LABELS);
		const warnings = validateNet(roads, model, terrain, ctx);
		if (ME.transitNet) {
			const transit = ME.transitNet(model);
			for (const w of validateNet(transit, model, terrain, ctx)) warnings.push(w);
			for (const w of validateCross(roads, transit, ctx)) warnings.push(w);
		}
		return warnings;
	}
	function validateCross(netA, netB, ctx) {
		const warnings = [];
		for (const a of netA.roads) {
			const ga = roadGeom(netA, a);
			if (!ga) continue;
			for (const b of netB.roads) {
				const gb = roadGeom(netB, b);
				if (!gb || boxesApart(ga, gb, 0)) continue;
				const cross = polyCross(ga.poly, gb.poly, []);
				if (!cross) continue;
				const za = zAt(netA, a, ctx, cross.t1), zb = zAt(netB, b, ctx, cross.t2);
				const at = `在(${cross.x.toFixed(1)},${cross.y.toFixed(1)})`, refs = [[netA.kind, a.id], [netB.kind, b.id]], pos = [cross.x, cross.y];
				if (Math.abs(za - zb) < SAME_LEVEL) W(warnings, refs, `${netA.label(a)}与${netB.label(b)}${at}同层交叉(两者不能相交，错开高度)`, pos);
				else if (Math.abs(za - zb) < 0.5) W(warnings, refs, `${netA.label(a)}与${netB.label(b)}${at}上下净空只有${Math.abs(za - zb).toFixed(2)}`, pos);
			}
		}
		return warnings;
	}
	function validateNet(net, bounds, terrain, ctx) {
		const model = net;
		const warnings = [];
		for (const r of model.roads) {
			const q = quadOf(model, r);
			const poly = polyline(q);
			const total = poly[poly.length - 1].s;
			const a = nodeOf(model, r.a), b = nodeOf(model, r.b);
			if (!a || !b) continue;
			const name = net.label(r);
			if (r.type === 'ground' && terrain) {
				// 平地路必须贴着地形(高度一致)且不能压在水上。
				const zOf = profileOf(model, r, ctx);
				let outside = false, floating = false, wet = false;
				const count = Math.max(1, Math.ceil(total / 0.5));
				for (let k = 0; k <= count; k++) {
					const t = tAtS(poly, total * k / count);
					const pp = evalQuad(q, t);
					if (pp[0] < 0 || pp[1] < 0 || pp[0] > terrain.w || pp[1] > terrain.h) { outside = true; continue; }
					if (Math.abs(ctx.height(pp[0], pp[1]) - zOf(t)) > 0.05) floating = true;
					const cx = Math.min(terrain.w - 1, Math.floor(pp[0])), cy = Math.min(terrain.h - 1, Math.floor(pp[1]));
					const level = terrain.water[cy * terrain.w + cx];
					if (!isNaN(level) && level > zOf(t) + 0.02) wet = true; // 水面高过路面才算泡在水里；地面以下的水(岸边平原格)没问题
				}
				const ref = [[net.kind, r.id]];
				if (outside) W(warnings, ref, `${name}超出地图`);
				if (floating && net.checkTerrainHeight !== false) W(warnings, ref, `${name}(平地)的高度和地形对不上，建议改成"贴合"/隧道/桥，或把节点高度设成地形高度`);
				if (wet) W(warnings, ref, `${name}(平地)路面低于水面(泡在水里)，建议改成桥`);
			}
			if (r.type !== 'hug') {
				const dz = Math.abs((a.z || 0) - (b.z || 0));
				if (dz > 1e-6 && total > 1e-6 && 1.5 * dz / total > MAX_SLOPE) W(warnings, [[net.kind, r.id]], `${name}头尾高度差${dz.toFixed(2)}但长度只有${total.toFixed(1)}，坡度太陡(最大${(150 * dz / total).toFixed(0)}%)，拉长或减小高度差`);
			}
		}
		// 不同层的交叉：高度差太小会穿模。(先比包围盒，绝大多数路对直接跳过)
		for (let i = 0; i < model.roads.length; i++) {
			const a = model.roads[i], ga = roadGeom(model, a);
			if (!ga) continue;
			for (let j = i + 1; j < model.roads.length; j++) {
				const b = model.roads[j];
				if (a.a === b.a || a.a === b.b || a.b === b.a || a.b === b.b) continue;
				const gb = roadGeom(model, b);
				if (!gb || boxesApart(ga, gb, 0)) continue;
				const cross = polyCross(ga.poly, gb.poly, []);
				if (!cross) continue;
				const za = zAt(model, a, ctx, cross.t1), zb = zAt(model, b, ctx, cross.t2);
				const refs = [[net.kind, a.id], [net.kind, b.id]], pos = [cross.x, cross.y];
				if (Math.abs(za - zb) < SAME_LEVEL) W(warnings, refs, `${net.label(a)}与${net.label(b)}在(${cross.x.toFixed(1)},${cross.y.toFixed(1)})同层交叉但没有路口${net.crossHint}`, pos);
				else if (Math.abs(za - zb) < 0.5) W(warnings, refs, `${net.label(a)}与${net.label(b)}在(${cross.x.toFixed(1)},${cross.y.toFixed(1)})上下净空只有${Math.abs(za - zb).toFixed(2)}`, pos);
			}
		}
		for (const n of model.nodes) {
			if (n.extern && !(n.x <= 0.01 || n.y <= 0.01 || n.x >= bounds.mapW - 0.01 || n.y >= bounds.mapH - 0.01)) W(warnings, [[net.nodeKind, n.id]], `${net.nodeLabel(n)}不在地图边界上`);
		}
		return warnings;
	}

	ME.LANE_PRESETS = LANE_PRESETS;
	ME.DEFAULT_ASSET = DEFAULT_ASSET;
	ME.LANE_WIDTH = LANE_WIDTH;
	ME.roadWidth = roadWidth;
	ME.addNode = addNode;
	ME.quadOf = quadOf;
	ME.evalQuad = evalQuad;
	ME.polyline = polyline;
	ME.roadLength = roadLength;
	ME.junctionKites = junctionKites;
	ME.junctionHull = junctionHull;
	ME.nearestOnRoad = nearestOnRoad;
	ME.tangentAt = tangentAt;
	ME.pickNode = pickNode;
	ME.angleSnapAt = angleSnapAt;
	ME.pickRoad = pickRoad;
	ME.zAt = zAt;
	ME.canSplit = canSplit;
	ME.splitRoadAt = splitRoadAt;
	ME.addRoad = addRoad;
	ME.deleteRoad = deleteRoad;
	ME.deleteNode = deleteNode;
	ME.moveNode = moveNode;
	ME.cleanup = cleanup;
	ME.planPieces = planPieces;
	ME.exportRoadnet = exportRoadnet;
	ME.validate = validate;
	ME.validateNet = validateNet;
	ME.validateCross = validateCross;
	ME.unitPieces = unitPieces;
	ME.mouthWalls = mouthWalls;
	ME.makeControls = makeControls;
	ME.subQuad = subQuad;
	ME.snapToEdge = snapToEdge;
	ME.moveNetNode = moveNetNode;
	ME.polyCross = polyCross;
	ME.SAME_LEVEL = SAME_LEVEL;
	ME.profileOf = profileOf;
	ME.bridgeChains = bridgeChains;
	ME.roadPieceMap = roadPieceMap;
	ME.evalQuad = evalQuad;
	ME.roadGeom = roadGeom;
	ME.isCorner = isCorner;
	ME.splitQuad = splitQuad;
	ME.tAtS = tAtS;
	ME.MAX_SLOPE = MAX_SLOPE;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
