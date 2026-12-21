// 绿化填充(纯逻辑，无DOM)：点一下空地，算出"这片空地"的多边形——以路边、地块边、已有绿化区、地面线路、地图边界为界。
// 依赖 model.js、roadnet.js、lots.js、greens.js、transit.js 和 vendor/clipper.js(全局 ClipperLib，多边形并/差/偏移)。
//
// 做法：以点击处为中心取一个边长 2*range 的方框(夹到地图内)，方框 − 所有障碍物，取包含点击点的那一块。
//  - 障碍物：地面层道路(平地/两种贴合/隧道口)的路面带=中心线向两侧各偏半个路宽，画到节点为止(平头)，
//    拐弯外侧缺的那个角用 ME.junctionKites 补上，宽窄不同的路相接处内侧的缺口用 ME.junctionHull 补上(和2D里画的路面一致)；地块缩进后的矩形(ME.lotRects，就是界面上画出来的那一块：
//    没有路的边上手动留的缩进是空地，可以填)；已有绿化区；
//    地面层的独立线路(按铁轨占地宽)。隧道和桥不算(它们不占地面)。
//  - 缝隙：相邻的地块之间、地块和路之间经常有零宽或者极窄的缝(两块地共用一个角、两条边差一点点不共线)。
//    直接做差会得到"自己碰自己"的轮廓(两片空地只靠一个点或一条缝连着)。所以先把障碍物整体外扩 CLOSE_DIST 再做差，
//    缝被合上、空地各自分开；取到那一块之后再外扩 CLOSE_DIST(尖角按 MITER_RESTORE 保留)，和**不合缝的原始空地**求交：
//    超出去的部分被障碍物裁掉，边界正好回到路边/地块边上，合缝时被削掉的细尖角(比如路边和地块边夹的小角)也一起回来。
//    求交时开 StrictlySimple：只在一点相碰的两片空地拆成两个多边形，结果不会"自己碰自己"。
//    代价：整条都窄于 2*CLOSE_DIST(1m) 的空地条带填不到(它在合缝时就和这一块断开了)。
//  - 贴着路的边最后再往路中心伸 ROAD_OVERLAP(0.5m)：游戏里弯路是一节节刚性路面拼的，和按采样折线算的路边对不齐，伸进去压在人行道下面。
//  - 这一块碰到了方框的边(而那条边不是地图边界) = 空地没闭合或者超出范围上限 → 拒绝，不会卡死。
//  - 这一块中间有孤立的障碍物(带洞) → 拒绝(绿化区是单环，表示不了洞)。
//  - 结果化简(弯路的路边按 SIMPLIFY_TOL 折线化；化简后万一自交就退回不化简的轮廓)，并在相邻地块的角点处补顶点：
//    这样每条边最多贴一个地块(greens.js 的相邻地块)。
(function (root) {
	const ME = root.ME = root.ME || {};

	const SCALE = 1000;                 // Clipper用整数坐标：1单位=0.001 element=1cm
	const FILL_RANGE_DEFAULT = 60;      // 默认范围上限(element)，600m
	const FILL_RANGE_MAX = 200;         // 硬上限，2000m
	const SIMPLIFY_TOL = 0.03;          // 化简容差(element)，0.3m
	const CLOSE_DIST = 0.05;            // 合缝距离(element)，0.5m：窄于1m的缝当成不存在
	const MITER_OUT = 10;               // 障碍物外扩时尖角保留到多尖(约11.5度以内才削平)
	const MERGE_OVERLAP = 0.003;        // 往路里伸的那一条和原结果多重叠这么多(element，3cm)再合并，免得取整误差留下细缝
	const ROAD_OVERLAP = 0.05;          // 填充结果贴着路的边往路中心伸这么多(element，0.5m)，压在人行道下面盖住弯路拼接的缝
	const REPAIR_DISTANCES = [0.002, 0.01, 0.03]; // 轮廓自相交时修补用的去点距离(地图单位)：2cm、10cm、30cm，从小到大试
	const MITER_RESTORE = 50;           // 空地扩回来时尖角保留到多尖(约2.3度)：多出来的部分反正会被原始空地裁掉
	const CORNER_SNAP = 0.03;           // 顶点离地块角点这么近就吸到角点上；角点落在边上这么近就在那里补一个顶点
	const MIN_HOLE_AREA = 0.05;         // 小于这个面积(element²)的洞当数值误差，忽略
	const TRANSIT_HALF = 0.4;           // 地面线路的半宽(=界面里线路绘制宽度的一半)
	const GROUND_TYPES = { ground: true, hug: true, fit: true, mouth: true };

	const toInt = (p) => ({ X: Math.round(p[0] * SCALE), Y: Math.round(p[1] * SCALE) });
	// 障碍物多边形统一成同一个绕向：并集按"非零环绕数"算，两个绕向相反的多边形重叠的地方会互相抵消成空地
	// (比如地块外矩形压着半条路：顺时针的地块 + 逆时针的路面带 → 重叠的那一条被当成没有障碍物)。
	const ringOf = (CL, pts) => { const p = pts.map(toInt); if (!CL.Clipper.Orientation(p)) p.reverse(); return p; };

	// 折线化简(Douglas-Peucker)，pts是开折线 [[x,y]...]。
	function simplifyOpen(pts, tol) {
		if (pts.length <= 2) return pts.slice();
		const keep = new Uint8Array(pts.length);
		keep[0] = keep[pts.length - 1] = 1;
		const stack = [[0, pts.length - 1]];
		while (stack.length) {
			const [i0, i1] = stack.pop();
			const a = pts[i0], b = pts[i1], dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
			let worst = -1, wd = tol;
			for (let i = i0 + 1; i < i1; i++) {
				const p = pts[i];
				let d;
				if (l2 < 1e-12) d = Math.hypot(p[0] - a[0], p[1] - a[1]);
				else { const f = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2)); d = Math.hypot(p[0] - (a[0] + dx * f), p[1] - (a[1] + dy * f)); }
				if (d > wd) { wd = d; worst = i; }
			}
			if (worst >= 0) { keep[worst] = 1; stack.push([i0, worst], [worst, i1]); }
		}
		return pts.filter((p, i) => keep[i]);
	}
	// 闭合环化简：从离第0点最远的点处切成两半，各自化简再拼起来。
	function simplifyRing(pts, tol) {
		const n = pts.length;
		if (n <= 4) return pts.slice();
		let far = 1, fd = -1;
		for (let i = 1; i < n; i++) { const d = Math.hypot(pts[i][0] - pts[0][0], pts[i][1] - pts[0][1]); if (d > fd) { fd = d; far = i; } }
		const first = simplifyOpen(pts.slice(0, far + 1), tol), second = simplifyOpen(pts.slice(far).concat([pts[0]]), tol);
		return first.slice(0, -1).concat(second.slice(0, -1));
	}

	// 一条路/线路的路面带(整数坐标的Paths)：中心线偏移half，两头平头。按路的几何缓存(roadGeom的结果对象在路动了之后会换新的)。
	function bandPaths(CL, g, half) {
		const key = Math.round(half * SCALE);
		if (g.bands && g.bands.has(key)) return g.bands.get(key);
		const path = [];
		for (const p of g.poly) { const q = { X: Math.round(p.x * SCALE), Y: Math.round(p.y * SCALE) }; if (!path.length || path[path.length - 1].X !== q.X || path[path.length - 1].Y !== q.Y) path.push(q); }
		let out = [];
		if (path.length >= 2) {
			const co = new CL.ClipperOffset(2, 0.01 * SCALE);
			co.AddPath(path, CL.JoinType.jtRound, CL.EndType.etOpenButt);
			out = new CL.Paths();
			co.Execute(out, half * SCALE);
			for (const p of out) if (!CL.Clipper.Orientation(p)) p.reverse();
		}
		if (!g.bands) g.bands = new Map();
		g.bands.set(key, out);
		return out;
	}
	// 闭合多边形整体圆角外扩delta(element)：结果=离原多边形不超过delta的所有点。
	function growRound(CL, paths, delta) {
		const co = new CL.ClipperOffset(2, 0.002 * SCALE);
		co.AddPaths(paths, CL.JoinType.jtRound, CL.EndType.etClosedPolygon);
		const out = new CL.Paths();
		co.Execute(out, delta * SCALE);
		return out;
	}
	// 闭合多边形整体外扩delta(element)。
	function grow(CL, paths, delta, miter) {
		const co = new CL.ClipperOffset(miter, 0.01 * SCALE);
		co.AddPaths(paths, CL.JoinType.jtMiter, CL.EndType.etClosedPolygon);
		const out = new CL.Paths();
		co.Execute(out, delta * SCALE);
		return out;
	}

	// 收集(x0,y0,x1,y1)范围内的障碍物：{paths:[整数多边形...], lots:[{id,corners}], owners:[{kind,id,path}](用来报告"洞是谁")}
	function collectObstacles(CL, model, x0, y0, x1, y1) {
		const paths = [], owners = [], roadPaths = [];   // roadPaths：只有路网道路的路面带和路口补角(填充结果往路里伸的时候用)
		const outside = (bx0, by0, bx1, by1) => bx1 < x0 || bx0 > x1 || by1 < y0 || by0 > y1;
		const ground = (r) => !!GROUND_TYPES[r.type];
		const addBands = (net, kind, halfOf, kites) => {
			for (const r of net.roads) {
				if (!ground(r)) continue;
				const g = ME.roadGeom(net, r);
				if (!g) continue;
				const half = halfOf(r);
				if (half <= 0 || outside(g.x0 - half, g.y0 - half, g.x1 + half, g.y1 + half)) continue;
				for (const p of bandPaths(CL, g, half)) { paths.push(p); owners.push({ kind, id: r.id, path: p }); if (kind === 'road') roadPaths.push(p); }
			}
			if (!kites) return;
			for (const n of net.nodes) {
				if (outside(n.x - 8, n.y - 8, n.x + 8, n.y + 8)) continue;
				for (const k of ME.junctionKites(net, n, ground)) { const p = ringOf(CL, k.pts); paths.push(p); if (kind === 'road') roadPaths.push(p); }
				const hull = ME.junctionHull(net, n, ground);   // 路口面：宽窄不同的路相接处内侧的缺口
				if (hull) { const p = ringOf(CL, hull.pts); paths.push(p); if (kind === 'road') roadPaths.push(p); }
			}
		};
		addBands(model, 'road', (r) => ME.roadWidth(r) / 2, true);
		if (ME.transitView) addBands(ME.transitView(model), 'tconn', () => TRANSIT_HALF, false);
		const lots = [];
		for (const rc of (ME.lotRects ? ME.lotRects(model) : [])) {
			if (outside(rc.x0, rc.y0, rc.x1, rc.y1)) continue;
			const p = ringOf(CL, rc.corners);
			paths.push(p); owners.push({ kind: 'lot', id: rc.id, path: p });
			lots.push(rc);
		}
		for (const g of model.greens || []) {
			if (g.pts.length < 3) continue;
			let bx0 = Infinity, by0 = Infinity, bx1 = -Infinity, by1 = -Infinity;
			for (const p of g.pts) { bx0 = Math.min(bx0, p[0]); by0 = Math.min(by0, p[1]); bx1 = Math.max(bx1, p[0]); by1 = Math.max(by1, p[1]); }
			if (outside(bx0, by0, bx1, by1)) continue;
			const p = ringOf(CL, g.pts);
			paths.push(p); owners.push({ kind: 'green', id: g.id, path: p });
		}
		return { paths, owners, lots, roadPaths };
	}

	// 轮廓收尾：吸到地块角点、在落在边中间的地块角点处补顶点、去重、统一成有符号面积>0。simplify=false时不做折线化简。
	function finishRing(raw, corners, simplify) {
		let pts = simplify ? simplifyRing(raw, SIMPLIFY_TOL) : raw.map((p) => [p[0], p[1]]);
		for (const p of pts) {
			for (const c of corners) if (Math.hypot(p[0] - c[0], p[1] - c[1]) < CORNER_SNAP) { p[0] = c[0]; p[1] = c[1]; break; }
		}
		// 落在边上的地块角点补成顶点：补到离它最近的那条边上(细长尖角里两条边可能都离它不到3cm，补错边会自相交)；补完自相交就不补。
		for (const c of corners) {
			if (pts.some((p) => Math.hypot(p[0] - c[0], p[1] - c[1]) < CORNER_SNAP)) continue;
			let best = -1, bestDist = CORNER_SNAP;
			for (let i = 0; i < pts.length; i++) {
				const a = pts[i], b = pts[(i + 1) % pts.length], dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
				if (l2 < 1e-12) continue;
				const f = ((c[0] - a[0]) * dx + (c[1] - a[1]) * dy) / l2;
				if (f <= 0 || f >= 1) continue;
				const dist = Math.hypot(c[0] - (a[0] + dx * f), c[1] - (a[1] + dy * f));
				if (dist < bestDist) { bestDist = dist; best = i; }
			}
			if (best < 0) continue;
			pts.splice(best + 1, 0, [c[0], c[1]]);
			if (ME.ringSelfIntersects(pts)) pts.splice(best + 1, 1);
		}
		pts = pts.filter((p, i) => { const q = pts[(i + pts.length - 1) % pts.length]; return Math.hypot(p[0] - q[0], p[1] - q[1]) > 1e-6; });
		if (pts.length >= 3 && ME.greenSignedArea(pts) < 0) pts.reverse();
		return pts;
	}

	// 合缝后取到的那一块(contour) → 外扩 CLOSE_DIST 再和原始空地(box − raw)求交，结果是严格简单多边形。
	// 包含点pt的那一块优先，没有(取整误差)就取面积最大的。洞(数值误差留下的小孔)不要，只取外环。没有结果返回null。
	function restoreFace(CL, contour, box, raw, pt) {
		const free = new CL.Paths();
		{
			const c = new CL.Clipper();
			c.AddPath(box, CL.PolyType.ptSubject, true);
			if (raw.length) c.AddPaths(raw, CL.PolyType.ptClip, true);
			c.Execute(CL.ClipType.ctDifference, free, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		}
		const c = new CL.Clipper();
		c.StrictlySimple = true;
		c.AddPaths(grow(CL, [contour], CLOSE_DIST, MITER_RESTORE), CL.PolyType.ptSubject, true);
		c.AddPaths(free, CL.PolyType.ptClip, true);
		const tree = new CL.PolyTree();
		c.Execute(CL.ClipType.ctIntersection, tree, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		let best = null, bestArea = 0;
		const visit = (nodes) => {
			for (const node of nodes) {
				if (!node.IsHole()) {
					const area = Math.abs(CL.Clipper.Area(node.Contour()));
					if (CL.Clipper.PointInPolygon(pt, node.Contour()) !== 0) area > 0 && (best = { node, inside: true, area });
					else if (!(best && best.inside) && area > bestArea) { best = { node, inside: false, area }; bestArea = area; }
				}
				visit(node.Childs());
			}
		};
		visit(tree.Childs());
		return best ? best.node.Contour() : null;
	}

	// 填充结果往路里伸：离结果 ROAD_OVERLAP 以内的路面(结果按圆角外扩，和路面带+路口补角的并集求交)，扣掉别的障碍物
	// (路有时压着地块的角，不能伸进地块/线路/别的绿化区)，再和结果合并。取包含pt的那块。失败返回null。
	// 必须用圆角外扩：尖角(路边和地块边夹的)用斜接外扩会沿着角平分线扎出去很远，一直扎到路中间。
	function extendIntoRoads(CL, ring, roadPaths, otherPaths, pt) {
		if (!roadPaths.length) return null;
		const roads = new CL.Paths();
		{
			const c = new CL.Clipper();
			c.AddPaths(roadPaths, CL.PolyType.ptSubject, true);
			c.Execute(CL.ClipType.ctUnion, roads, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		}
		const band = new CL.Paths();
		{
			const c = new CL.Clipper();
			c.AddPaths(growRound(CL, [ring], ROAD_OVERLAP), CL.PolyType.ptSubject, true);
			// 路面也外扩一点点再求交：结果的边界和路面边界是分别取整的，可能差1cm，不重叠的话合并后会留下一条细缝。
			c.AddPaths(grow(CL, roads, MERGE_OVERLAP, MITER_OUT), CL.PolyType.ptClip, true);
			c.Execute(CL.ClipType.ctIntersection, band, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		}
		if (!band.length) return null;
		if (otherPaths.length) {
			const c = new CL.Clipper(), rest = new CL.Paths();
			c.AddPaths(band, CL.PolyType.ptSubject, true);
			c.AddPaths(otherPaths, CL.PolyType.ptClip, true);
			c.Execute(CL.ClipType.ctDifference, rest, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
			if (!rest.length) return null;
			band.length = 0;
			for (const p of rest) band.push(p);
		}
		const c = new CL.Clipper();
		c.StrictlySimple = true;
		c.AddPath(ring, CL.PolyType.ptSubject, true);
		c.AddPaths(band, CL.PolyType.ptClip, true);
		const tree = new CL.PolyTree();
		c.Execute(CL.ClipType.ctUnion, tree, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		for (const node of tree.Childs()) {
			if (!node.IsHole() && CL.Clipper.PointInPolygon(pt, node.Contour()) !== 0) return node.Contour();
		}
		return null;
	}

	// 轮廓修补：去掉相距不到d(地图单位)的点和几乎共线的点(Clipper.CleanPolygon)，再整理成严格简单多边形，取包含pt的那块(没有就取最大的)。
	function repairRing(CL, outline, d, pt) {
		const cleaned = CL.Clipper.CleanPolygon(outline.map(toInt), d * SCALE);
		if (cleaned.length < 3) return null;
		let best = null, bestArea = 0;
		for (const p of CL.Clipper.SimplifyPolygon(cleaned, CL.PolyFillType.pftNonZero)) {
			const area = Math.abs(CL.Clipper.Area(p));
			if (area <= 0) continue;
			if (CL.Clipper.PointInPolygon(pt, p) !== 0) return p.map((q) => [q.X / SCALE, q.Y / SCALE]);
			if (area > bestArea) { bestArea = area; best = p; }
		}
		return best ? best.map((q) => [q.X / SCALE, q.Y / SCALE]) : null;
	}

	// 测试用：(x,y)所在的原始空地(方框 − 不合缝的障碍物，严格简单)那一块的面积，点不在空地上返回0。
	// 填充结果比它小多少，就是合缝/化简丢掉的面积(上限：原始空地可能经过窄缝连着别的空地)。
	function fillFreeAreaAt(model, x, y, opts) {
		const CL = root.ClipperLib;
		const range = Math.max(1, Math.min(FILL_RANGE_MAX, (opts && opts.range) || FILL_RANGE_DEFAULT));
		const x0 = Math.max(0, x - range), y0 = Math.max(0, y - range), x1 = Math.min(model.mapW, x + range), y1 = Math.min(model.mapH, y + range);
		const obstacles = collectObstacles(CL, model, x0, y0, x1, y1);
		const box = [[x0, y0], [x1, y0], [x1, y1], [x0, y1]].map(toInt);
		const u = new CL.Clipper(), raw = new CL.Paths();
		u.AddPaths(obstacles.paths, CL.PolyType.ptSubject, true);
		u.Execute(CL.ClipType.ctUnion, raw, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		const c = new CL.Clipper(), free = new CL.Paths();
		c.StrictlySimple = true;
		c.AddPath(box, CL.PolyType.ptSubject, true);
		c.AddPaths(raw, CL.PolyType.ptClip, true);
		c.Execute(CL.ClipType.ctDifference, free, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
		const pt = toInt([x, y]);
		let area = 0;
		for (const p of free) {
			const a = CL.Clipper.Area(p) / (SCALE * SCALE);
			if (CL.Clipper.PointInPolygon(pt, p) !== 0) area += a;   // 外环为正、洞为负
		}
		return Math.max(0, area);
	}

	// 在(x,y)处填充。opts: {range(范围上限，element，默认60，硬上限200)}。
	// 返回 {pts:[[x,y]...](有符号面积>0), area} | {error, refs?:[[kind,id]...]}。不改模型，调用方自己 ME.addGreen。
	function fillGreenAt(model, x, y, opts) {
		const CL = root.ClipperLib;
		if (!CL) return { error: '缺少 vendor/clipper.js，填充不可用' };
		const range = Math.max(1, Math.min(FILL_RANGE_MAX, (opts && opts.range) || FILL_RANGE_DEFAULT));
		const mapW = model.mapW, mapH = model.mapH;
		if (!(x > 0 && y > 0 && x < mapW && y < mapH)) return { error: '点在地图外面' };
		const x0 = Math.max(0, x - range), y0 = Math.max(0, y - range), x1 = Math.min(mapW, x + range), y1 = Math.min(mapH, y + range);
		const obstacles = collectObstacles(CL, model, x0, y0, x1, y1);
		const box = [[x0, y0], [x1, y0], [x1, y1], [x0, y1]].map(toInt);

		// 障碍物并成一体(raw)，再外扩一份(合缝，solid)。
		const raw = new CL.Paths();
		let solid = new CL.Paths();
		if (obstacles.paths.length) {
			const u = new CL.Clipper();
			u.AddPaths(obstacles.paths, CL.PolyType.ptSubject, true);
			u.Execute(CL.ClipType.ctUnion, raw, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);
			solid = grow(CL, raw, CLOSE_DIST, MITER_OUT);
		}
		const clipper = new CL.Clipper();
		clipper.AddPath(box, CL.PolyType.ptSubject, true);
		if (solid.length) clipper.AddPaths(solid, CL.PolyType.ptClip, true);
		const tree = new CL.PolyTree();
		clipper.Execute(CL.ClipType.ctDifference, tree, CL.PolyFillType.pftNonZero, CL.PolyFillType.pftNonZero);

		// 找包含点击点的那一块：外环里、且不在它任何一个洞里；洞里面还可能套着更小的空地(比如环路围起来的街区)，所以要递归。
		const pt = toInt([x, y]);
		const find = (nodes) => {
			for (const node of nodes) {
				if (node.IsHole() || CL.Clipper.PointInPolygon(pt, node.Contour()) === 0) continue;
				for (const hole of node.Childs()) {
					if (CL.Clipper.PointInPolygon(pt, hole.Contour()) === 0) continue;
					return find(hole.Childs());   // 点在洞里：要么在洞里套着的空地上，要么在障碍物上(null)
				}
				return node;
			}
			return null;
		};
		const face = find(tree.Childs());
		if (!face) return { error: '这里不是空地(点在路、地块或绿化区上，或者紧贴着它们)' };

		// 没闭合/超出范围：这一块碰到了方框的边，而那条边不是地图边界。
		const ix0 = Math.round(x0 * SCALE), iy0 = Math.round(y0 * SCALE), ix1 = Math.round(x1 * SCALE), iy1 = Math.round(y1 * SCALE);
		for (const p of face.Contour()) {
			if ((p.X <= ix0 && x0 > 0) || (p.Y <= iy0 && y0 > 0) || (p.X >= ix1 && x1 < mapW) || (p.Y >= iy1 && y1 < mapH)) {
				return { error: `这片空地没有被路/地块围起来，或者超出了范围上限(${(range * 10).toFixed(0)}m)` };
			}
		}
		// 带洞：中间有孤立的障碍物。
		for (const hole of face.Childs()) {
			const area = Math.abs(CL.Clipper.Area(hole.Contour())) / (SCALE * SCALE);
			if (area < MIN_HOLE_AREA) continue;
			const inside = obstacles.owners.find((o) => CL.Clipper.PointInPolygon(o.path[0], hole.Contour()) !== 0);
			const names = { road: '路', tconn: '线路连线', lot: '地块', green: '绿化' };
			return { error: `这片空地中间有孤立的${inside ? names[inside.kind] + inside.id : '障碍物'}，绿化区不能带洞；请分几块手画，或者先把它和周围连起来`, refs: inside ? [[inside.kind, inside.id]] : [] };
		}

		// 扩回原来的边界：外扩后和原始空地(方框 − 不合缝的障碍物)求交，取包含点击点的那一块(找不到就取最大的)。
		let ring = restoreFace(CL, face.Contour(), box, raw, toInt([x, y]));
		if (!ring) return { error: '这片空地太小' };
		// 贴着路的边往路里伸 ROAD_OVERLAP：弯路在游戏里是一节节刚性路面拼的，和这里按采样折线算的路边对不齐，会露出缝；
		// 伸进去压在人行道下面(游戏里绿化地面比人行道低一点)就看不出来了。只往路里伸，不伸进地块/线路/别的绿化区。
		ring = extendIntoRoads(CL, ring, obstacles.roadPaths, obstacles.paths.filter((p) => !obstacles.roadPaths.includes(p)), toInt([x, y])) || ring;

		const outline = ring.map((p) => [p.X / SCALE, p.Y / SCALE]);
		const corners = [];
		for (const rc of obstacles.lots) for (const c of rc.corners) corners.push([c[0], c[1]]);
		let pts = finishRing(outline, corners, true);
		if (pts.length >= 3 && ME.ringSelfIntersects(pts)) pts = finishRing(outline, corners, false);
		// 还自相交：多半是细长尖角的尖上有几个挤在一起的点，某个点差不到1cm就压到了对面的边上(整数坐标里是简单多边形，
		// 换回小数后差一点点就算相交)。逐步加大距离把挤在一起/几乎共线的点去掉，再让Clipper重新整理成简单多边形。
		for (const d of REPAIR_DISTANCES) {
			if (pts.length >= 3 && !ME.ringSelfIntersects(pts)) break;
			const repaired = repairRing(CL, outline, d, toInt([x, y]));
			if (repaired) pts = finishRing(repaired, corners, false);
		}
		if (pts.length < 3) return { error: '这片空地太小' };
		const area = ME.greenSignedArea(pts);
		if (area < 1e-3) return { error: '这片空地太小' };
		if (ME.ringSelfIntersects(pts)) return { error: '算出来的边界自相交(这片空地的形状太细碎)，请手画' };
		return { pts, area };
	}

	ME.FILL_RANGE_DEFAULT = FILL_RANGE_DEFAULT;
	ME.FILL_RANGE_MAX = FILL_RANGE_MAX;
	ME.FILL_CLOSE_DIST = CLOSE_DIST;
	ME.simplifyRing = simplifyRing;
	ME.fillGreenAt = fillGreenAt;
	ME.fillFreeAreaAt = fillFreeAreaAt;
	ME.fillFinishRing = finishRing;   // 测试用
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
