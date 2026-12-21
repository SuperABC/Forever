// 绿化区(green)：一个成环的2D多边形(可以是凹的，不能自交)，可选地把若干条边"连"到真实道路上。
// 模型：model.greens = [{id, pts:[[x,y],...], links:[{edge, roadId, t, x, y}], modId, adj?:[地块id|null,...]}]
//   adj   每条边相邻的地块id(和pts等长)，由greenAdjacency按几何自动算，保存文件时刷新；只是记录，编辑器自己每次现算。
//   modId 指定的green mod id；''(旧文件没有这个字段也当空)=游戏按权重随机选。游戏里该id没注册/没启用时也退化成随机。
//   pts   顶点，不重复首点；edge=i 指 pts[i]->pts[(i+1)%n] 这条边。
//   links 这条边连到哪条用户road；(x,y)=用户点路时路上的落点，t=该点的Bezier参数。
//         用户road被切开(双击加路口)后roadId/t会失效，所以导出时优先按roadId+落点复核，不行再按落点找最近的路(容差LINK_TOL)。
// 导出格式见 Source/Basic/map/roadnet_file.md：output.greens=[{points:[[x,y]..], links:[{edge, road:output.roads下标}], id, lots:[output.lots下标|-1,...]}]，
// 顶点统一成有符号面积>0；lots和points等长，第i项=边i(points[i]->points[i+1])相邻的地块，-1=没有。依赖 model.js、roadnet.js、lots.js。
(function (root) {
	const ME = root.ME = root.ME || {};

	const LINK_TOL = 0.6;   // 导出时落点到路的最大距离(element)
	const EPS = 1e-9;
	const W = ME.W;
	const ADJ_DIST = 0.1;          // 绿化区的边离地块矩形(缩进后)的边不超过这么远(1m)才算贴着
	const ADJ_MIN_OVERLAP = 0.5;   // 且重叠长度至少占这条边的一半

	function signedArea(pts) {
		let s = 0;
		for (let i = 0; i < pts.length; i++) { const a = pts[i], b = pts[(i + 1) % pts.length]; s += a[0] * b[1] - b[0] * a[1]; }
		return s / 2;
	}

	function orient(a, b, c) {
		const v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
		return v > EPS ? 1 : v < -EPS ? -1 : 0;
	}
	function onSeg(a, b, p) {
		return Math.min(a[0], b[0]) - EPS <= p[0] && p[0] <= Math.max(a[0], b[0]) + EPS && Math.min(a[1], b[1]) - EPS <= p[1] && p[1] <= Math.max(a[1], b[1]) + EPS;
	}
	// 线段ab和cd是否相交(含端点接触、共线重叠)。
	function segmentsIntersect(a, b, c, d) {
		const o1 = orient(a, b, c), o2 = orient(a, b, d), o3 = orient(c, d, a), o4 = orient(c, d, b);
		if (o1 !== o2 && o3 !== o4) return true;
		if (o1 === 0 && onSeg(a, b, c)) return true;
		if (o2 === 0 && onSeg(a, b, d)) return true;
		if (o3 === 0 && onSeg(c, d, a)) return true;
		if (o4 === 0 && onSeg(c, d, b)) return true;
		return false;
	}

	// 闭合环是否自交(相邻边只共享一个端点，不算)。
	function ringSelfIntersects(pts) {
		const n = pts.length;
		if (n < 4) return false;
		for (let i = 0; i < n; i++) {
			for (let j = i + 2; j < n; j++) {
				if (i === 0 && j === n - 1) continue;
				if (segmentsIntersect(pts[i], pts[(i + 1) % n], pts[j], pts[(j + 1) % n])) return true;
			}
		}
		return false;
	}

	// 正在画的折线(未闭合)再加一个点p后是否自交：新边 last->p 不能碰到前面除相邻边以外的任何边。
	function canAppendVertex(pts, p) {
		const n = pts.length;
		if (n === 0) return true;
		const last = pts[n - 1];
		if (Math.hypot(last[0] - p[0], last[1] - p[1]) < 1e-6) return false;
		for (let i = 0; i + 1 < n - 1; i++) {
			if (segmentsIntersect(pts[i], pts[i + 1], last, p)) return false;
		}
		// 相邻边(n-2 -> n-1)：只允许共享last这个端点，不允许折回去重叠。
		if (n >= 2 && orient(pts[n - 2], last, p) === 0 && onSeg(pts[n - 2], last, p) && !(p[0] === last[0] && p[1] === last[1])) {
			const dx1 = last[0] - pts[n - 2][0], dy1 = last[1] - pts[n - 2][1], dx2 = p[0] - last[0], dy2 = p[1] - last[1];
			if (dx1 * dx2 + dy1 * dy2 < 0) return false;
		}
		return true;
	}
	// 闭合(最后一点连回第一点)是否合法：闭合边不能碰到除两端相邻边以外的边，且至少3个点、面积不为0。
	function canClose(pts) {
		const n = pts.length;
		if (n < 3) return false;
		if (Math.abs(signedArea(pts)) < 1e-6) return false;
		return !ringSelfIntersects(pts);
	}

	function pointInRing(x, y, pts) {
		let inside = false;
		for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
			if (((pts[i][1] > y) !== (pts[j][1] > y)) && (x < (pts[j][0] - pts[i][0]) * (y - pts[i][1]) / (pts[j][1] - pts[i][1]) + pts[i][0])) inside = !inside;
		}
		return inside;
	}

	function segDistance(a, b, x, y) {
		const dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
		let f = l2 > EPS ? ((x - a[0]) * dx + (y - a[1]) * dy) / l2 : 0;
		f = Math.max(0, Math.min(1, f));
		return Math.hypot(x - (a[0] + dx * f), y - (a[1] + dy * f));
	}

	// modId：指定的green mod id(如green_park)，''=交给游戏按权重随机选。
	function addGreen(model, pts, modId) {
		const green = { id: model.nextId++, pts: pts.map((p) => [p[0], p[1]]), links: [], modId: modId || '' };
		model.greens.push(green);
		return green;
	}
	function greenOf(model, id) { return (model.greens || []).find((g) => g.id === id); }
	function deleteGreen(model, id) { model.greens = model.greens.filter((g) => g.id !== id); }

	// 离(x,y)最近的绿化区边(半径内)：{green, edge, dist}。
	function pickGreenEdge(model, x, y, radius, onlyGreenId) {
		let best = null;
		for (const g of model.greens || []) {
			if (onlyGreenId !== undefined && g.id !== onlyGreenId) continue;
			const n = g.pts.length;
			for (let i = 0; i < n; i++) {
				const d = segDistance(g.pts[i], g.pts[(i + 1) % n], x, y);
				if (d <= radius && (!best || d < best.dist)) best = { green: g, edge: i, dist: d };
			}
		}
		return best;
	}
	// 点在哪个绿化区内(后建的优先)。
	function pickGreen(model, x, y) {
		const list = model.greens || [];
		for (let i = list.length - 1; i >= 0; i--) if (pointInRing(x, y, list[i].pts)) return list[i];
		return null;
	}

	// 给edge设置连路(同一条边只保留一个连接，重复设置覆盖)；(x,y,t)是路上的落点。
	function setLink(green, edge, road, t, x, y) {
		green.links = green.links.filter((l) => l.edge !== edge);
		green.links.push({ edge, roadId: road.id, t, x, y });
		green.links.sort((a, b) => a.edge - b.edge);
	}
	function removeLink(green, edge) { green.links = green.links.filter((l) => l.edge !== edge); }

	// 把link解析成当前模型里的{road, t}；路已经没了/落点离路太远返回null。
	function resolveLink(model, link) {
		const road = ME.roadOf(model, link.roadId);
		if (road) {
			const hit = ME.nearestOnRoad(model, road, link.x, link.y);
			if (hit.dist <= LINK_TOL) return { road, t: hit.t };
		}
		const hit = ME.pickRoad(model, link.x, link.y, LINK_TOL);
		return hit ? { road: hit.road, t: hit.t } : null;
	}

	// 所有地块实际占的矩形 [{id, corners:[4个角], x0,y0,x1,y1}]：扣掉四向缩进之后的内矩形(游戏里的Lot就是这个范围，界面上画的也是它)。
	// 缩进那一圈不属于地块：临街的边上它被路面盖住；没有路的边上手动填了缩进的话，那一条是空地，绿化可以填、也可以贴着地块的边。
	// 缩进把地块吃光时退回外矩形。给绿化填充(障碍物)和greenAdjacency(相邻地块)用。
	const ONE_PIECE = { get: () => [0] };   // describeLot要的"每条路展开成几段"：能当边界的路(平地/地形贴合路面)都是1段，这里不需要地形
	function lotRects(model) {
		const out = [];
		for (const lot of model.lots || []) {
			const info = ME.describeLot ? ME.describeLot(model, lot, ONE_PIECE) : null;
			if (!info) continue;
			const inner = ME.insetCorners(info.corners, info.directions.map((d) => d.margin));
			const corners = inner ? inner.map((c) => [c[0], c[1]]) : info.corners.map((c) => [c[0], c[1]]);
			let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
			for (const c of corners) { x0 = Math.min(x0, c[0]); y0 = Math.min(y0, c[1]); x1 = Math.max(x1, c[0]); y1 = Math.max(y1, c[1]); }
			out.push({ id: lot.id, corners, x0, y0, x1, y1 });
		}
		return out;
	}
	// 每条边相邻的地块：[地块id|null,...](和pts等长)。一条边贴着某个地块矩形的边(两端离那条边所在直线都不超过ADJ_DIST，
	// 且重叠长度>=这条边的一半)就记这个地块；贴着多个取重叠最长的。rects可省(lotRects的结果，批量算时传进来复用)。
	function greenAdjacency(model, green, rects) {
		rects = rects || lotRects(model);
		const n = green.pts.length, out = [];
		for (let i = 0; i < n; i++) {
			const a = green.pts[i], b = green.pts[(i + 1) % n], len = Math.hypot(b[0] - a[0], b[1] - a[1]);
			let best = null, bestOv = 0;
			if (len > 1e-9) {
				const bx0 = Math.min(a[0], b[0]) - ADJ_DIST, by0 = Math.min(a[1], b[1]) - ADJ_DIST, bx1 = Math.max(a[0], b[0]) + ADJ_DIST, by1 = Math.max(a[1], b[1]) + ADJ_DIST;
				for (const rc of rects) {
					if (rc.x1 < bx0 || rc.x0 > bx1 || rc.y1 < by0 || rc.y0 > by1) continue;
					for (let k = 0; k < 4; k++) {
						const p = rc.corners[k], q = rc.corners[(k + 1) % 4];
						const ex = q[0] - p[0], ey = q[1] - p[1], el = Math.hypot(ex, ey);
						if (el < 1e-9) continue;
						const ux = ex / el, uy = ey / el;
						const da = Math.abs((a[1] - p[1]) * ux - (a[0] - p[0]) * uy), db = Math.abs((b[1] - p[1]) * ux - (b[0] - p[0]) * uy);
						if (da > ADJ_DIST || db > ADJ_DIST) continue;
						const ta = (a[0] - p[0]) * ux + (a[1] - p[1]) * uy, tb = (b[0] - p[0]) * ux + (b[1] - p[1]) * uy;
						const ov = Math.min(el, Math.max(ta, tb)) - Math.max(0, Math.min(ta, tb));
						if (ov > bestOv) { bestOv = ov; best = rc.id; }
					}
				}
			}
			out.push(best !== null && bestOv >= len * ADJ_MIN_OVERLAP ? best : null);
		}
		return out;
	}
	// 把每个绿化区的adj刷新成当前几何的结果(保存文件前调)。
	function refreshGreenAdjacency(model) {
		const rects = lotRects(model);
		for (const gr of model.greens || []) gr.adj = greenAdjacency(model, gr, rects);
	}

	// 该用户road展开的第几段output road：t落在哪一段(t0..t1)里，没落进去取最近的。
	function pieceIndexAt(ranges, t) {
		if (!ranges || !ranges.length) return 0;
		let best = 0, bestGap = Infinity;
		for (let k = 0; k < ranges.length; k++) {
			const gap = t < ranges[k].t0 ? ranges[k].t0 - t : (t > ranges[k].t1 ? t - ranges[k].t1 : 0);
			if (gap < bestGap) { bestGap = gap; best = k; }
		}
		return best;
	}

	// 导出到output.greens。pieceRanges: Map(roadId -> [{t0,t1}])，和roadPieces一一对应。
	function exportGreens(model, terrain, output, roadPieces, warnings, pieceRanges) {
		output.greens = [];
		const rects = lotRects(model), lotIndex = output.lotIndexById || new Map();
		for (const g of model.greens || []) {
			const ref = [['green', g.id]];
			if (g.pts.length < 3) { W(warnings, ref, `绿化${g.id}少于3个顶点，已跳过`); continue; }
			if (Math.abs(signedArea(g.pts)) < 1e-6) { W(warnings, ref, `绿化${g.id}面积为0，已跳过`); continue; }
			if (ringSelfIntersects(g.pts)) { W(warnings, ref, `绿化${g.id}的边自相交，已跳过`); continue; }
			let pts = g.pts.map((p) => [p[0], p[1]]);
			const n = pts.length;
			const reversed = signedArea(pts) < 0;
			if (reversed) pts.reverse();
			// 顶点反转后，原来的边e变成边 (n-2-e) mod n。
			const edgeOf = (e) => (reversed ? (n - 2 - e + 2 * n) % n : e);
			const links = [];
			for (const link of g.links || []) {
				if (link.edge < 0 || link.edge >= n) continue;
				const hit = resolveLink(model, link);
				const pieces = hit ? roadPieces.get(hit.road.id) : null;
				if (!hit || !pieces || !pieces.length) { W(warnings, ref, `绿化${g.id}第${link.edge}条边连的路已不存在，这条连接被忽略`); continue; }
				const k = pieceIndexAt(pieceRanges ? pieceRanges.get(hit.road.id) : null, hit.t);
				links.push({ edge: edgeOf(link.edge), road: pieces[Math.min(k, pieces.length - 1)] });
			}
			links.sort((a, b) => a.edge - b.edge);
			// 每条边相邻的地块(output.lots下标，-1=没有；地块被跳过没导出也是-1)。
			const adj = greenAdjacency(model, g, rects), lots = new Array(n).fill(-1);
			for (let e = 0; e < n; e++) if (adj[e] !== null && lotIndex.has(adj[e])) lots[edgeOf(e)] = lotIndex.get(adj[e]);
			output.greens.push({ points: pts, links, id: g.modId || '', lots });
			if (terrain) {
				for (const p of pts) {
					if (p[0] < 0 || p[1] < 0 || p[0] > terrain.w || p[1] > terrain.h) { W(warnings, ref, `绿化${g.id}超出地图`); break; }
				}
			}
		}
	}

	ME.greenSignedArea = signedArea;
	ME.ringSelfIntersects = ringSelfIntersects;
	ME.canAppendVertex = canAppendVertex;
	ME.canCloseGreen = canClose;
	ME.pointInRing = pointInRing;
	ME.addGreen = addGreen;
	ME.greenOf = greenOf;
	ME.deleteGreen = deleteGreen;
	ME.pickGreenEdge = pickGreenEdge;
	ME.pickGreen = pickGreen;
	ME.setGreenLink = setLink;
	ME.removeGreenLink = removeLink;
	ME.resolveGreenLink = resolveLink;
	ME.exportGreens = exportGreens;
	ME.lotRects = lotRects;
	ME.greenAdjacency = greenAdjacency;
	ME.refreshGreenAdjacency = refreshGreenAdjacency;
	ME.segmentsIntersect = segmentsIntersect;
	ME.segDistance = segDistance;
	ME.pieceIndexAt = pieceIndexAt;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
