// 吸附(纯逻辑，无DOM)。路网和独立线路共用一套；新建和拖动共用同一组开关。依赖 model.js、roadnet.js、lots.js、greens.js、transit.js。
//
// 1) 画路/画线路时的落点：snapPoint(U, w)、ctrlSnap(U, w)、angleSnap(U, w)
//    U = { net:{nodes,roads}(路网=model，线路=ME.transitView(model)), model(取地块/地图尺寸), segKey:'road'|'conn'(落点引用里"线中间"的键),
//          opts:{snapNode,snapLot,snapEdge,snapSeg,snapAngle,shape:'line'|'curve'}, pending:{a:{x,y,ref}}|null(正在画的起点), r(拾取半径，地图单位) }
// 2) 拖动节点时的角度吸附(让两侧在节点处相切)：dragNodeSnap(net, nodeId, w, tol)
// 3) 拖动曲线控制点时的角度吸附(让曲线在端点处和相邻的路相切)：dragCtrlSnap(net, road, w, tol)
// 4) 绿化区顶点的吸附(新建和拖动)：greenSnap(model, w, opts, r, exclude)
// 5) 地块角点：lotCornerSnap(model, w, r, excludeNode)
(function (root) {
	const ME = root.ME = root.ME || {};

	const ANGLE_SNAP_DEG = 10;
	const CTRL_SNAP_RANGE = 20;   // 画曲线选控制点时，只考虑鼠标这个地图距离(element)内的节点
	const CTRL_LINE_TOL = 2;      // 鼠标离延长线/交点这么近(地图单位)才吸附；离得远就不吸，控制点跟着鼠标走

	// 最近的地块角点(半径r内)。excludeNode：正在拖的节点，它自己连着的地块角点会跟着动，不参与吸附。
	function lotCornerSnap(model, w, r, excludeNode) {
		let best = null, bd = r;
		for (const lot of model.lots) {
			if (excludeNode !== null && excludeNode !== undefined) {
				// 基准点挂在这个节点上、或者挂在连着这个节点的路中间：角点会跟着节点动。
				const follows = (ref) => (ref !== null && typeof ref === 'object' ? (() => { const r = ME.roadOf(model, ref.road); return !!r && (r.a === excludeNode || r.b === excludeNode); })() : ref === excludeNode);
				if (follows(lot.a) || follows(lot.b)) continue;
			}
			const cs = ME.lotCorners(model, lot);
			if (!cs) continue;
			for (const c of cs) { const d = Math.hypot(c[0] - w[0], c[1] - w[1]); if (d < bd) { bd = d; best = [c[0], c[1]]; } }
		}
		return best;
	}

	// 吸附角度：起点是已连了路的节点(或路中间)时，终点(直线)/控制点(曲线)吸到垂直(直角)或沿已连道路延长(平角，只限节点)的射线上。
	function angleSnap(U, w) {
		const p = U.pending;
		if (!U.opts.snapAngle || !p || !p.a.ref) return null;
		const origin = p.a.ref.node !== undefined ? { node: p.a.ref.node } : (p.a.ref[U.segKey] !== undefined ? { road: p.a.ref[U.segKey], t: p.a.ref.t } : null);
		return origin ? ME.angleSnapAt(U.net, origin, w[0], w[1], ANGLE_SNAP_DEG) : null;
	}

	// 节点n上每条路"往外延长"的射线：[{origin:[x,y], dir:[dx,dy](单位，背离那条路), road}]。except=不算这条路。
	function extensionRays(net, n, except) {
		const out = [];
		for (const r of ME.roadsAt(net, n.id)) {
			if (except && r.id === except.id) continue;
			let toward = r.ctrl;
			if (!toward) { const o = ME.nodeOf(net, r.a === n.id ? r.b : r.a); toward = o ? [o.x, o.y] : null; }
			if (!toward) continue;
			const dx = n.x - toward[0], dy = n.y - toward[1], len = Math.hypot(dx, dy);
			if (len < 1e-9) continue;
			out.push({ origin: [n.x, n.y], dir: [dx / len, dy / len], node: n.id, road: r });
		}
		return out;
	}
	// w到射线的垂足(只算射线正向)：{point, dist}，在射线背面返回null。
	function onRay(L, w) {
		const vx = w[0] - L.origin[0], vy = w[1] - L.origin[1];
		const along = vx * L.dir[0] + vy * L.dir[1];
		if (along < 0.05) return null;
		return { point: [L.origin[0] + L.dir[0] * along, L.origin[1] + L.dir[1] * along], dist: Math.abs(vx * L.dir[1] - vy * L.dir[0]) };
	}
	// 两条射线的交点(都在各自正向)，平行/在背面返回null。
	function rayCross(A, B) {
		const det = A.dir[0] * B.dir[1] - A.dir[1] * B.dir[0];
		if (Math.abs(det) < 1e-4) return null;
		const qx = B.origin[0] - A.origin[0], qy = B.origin[1] - A.origin[1];
		const ta = (qx * B.dir[1] - qy * B.dir[0]) / det, tb = (qx * A.dir[1] - qy * A.dir[0]) / det;
		if (ta < 0.05 || tb < 0.05) return null;
		return [A.origin[0] + A.dir[0] * ta, A.origin[1] + A.dir[1] * ta];
	}

	// 画曲线、选控制点阶段的吸附：
	//  1) 起点的直角/平角射线(同直线终点的 angleSnap)；
	//  2) 鼠标附近各个节点的"延长线"——用曲线去接另一条路的端点时，控制点落在它的延长线上才能和那条路相切；
	//  3) 两者同时够得着时，吸到两条线的交点。
	// 返回 {point, dir, origin, guides:[{origin,dir}], both}，没吸到返回null。
	function ctrlSnap(U, w) {
		if (!U.opts.snapAngle) return null;
		const net = U.net;
		const start = angleSnap(U, w);
		const startNodeId = U.pending && U.pending.a.ref ? U.pending.a.ref.node : undefined;
		const lines = [];
		for (const n of net.nodes) {
			if (n.id === startNodeId || Math.hypot(n.x - w[0], n.y - w[1]) > CTRL_SNAP_RANGE) continue;
			for (const L of extensionRays(net, n)) lines.push(L);
		}
		let ext = null;
		for (const L of lines) {
			const hit = onRay(L, w);
			if (hit && hit.dist <= CTRL_LINE_TOL && (!ext || hit.dist < ext.dist)) ext = { L, dist: hit.dist, point: hit.point };
		}
		if (start) {
			let best = null;
			for (const L of lines) {
				const pt = rayCross(start, L);
				if (!pt) continue;
				const d = Math.hypot(pt[0] - w[0], pt[1] - w[1]);
				if (d <= CTRL_LINE_TOL * 1.5 && (!best || d < best.d)) best = { d, pt, L };
			}
			if (best) return { point: best.pt, dir: start.dir, origin: start.origin, guides: [{ origin: start.origin, dir: start.dir }, { origin: best.L.origin, dir: best.L.dir }], both: true };
			return Object.assign({}, start, { guides: [{ origin: start.origin, dir: start.dir }] });
		}
		if (ext) return { point: ext.point, dir: ext.L.dir, origin: ext.L.origin, guides: [{ origin: ext.L.origin, dir: ext.L.dir }] };
		return null;
	}

	function pickSeg(U, x, y, r) {
		const h = ME.pickRoad(U.net, x, y, r);
		return h && { seg: h.road, t: h.t, x: h.x, y: h.y };
	}
	// 不含角度的落点：节点 / 地块角点 / 地图边界(城外连接点) / 线中间(T口) / 自由点。各自有独立开关。
	// 返回 {kind:'node'|'corner'|'extern'|'road'|'free', point:[x,y], ref}；ref 是 addRoad/addTConn 的端点引用。
	function snapPointBase(U, w) {
		const r = U.r, R = U.opts;
		const free = { kind: 'free', point: w, ref: { x: w[0], y: w[1] } };
		if (R.snapNode) {
			const node = ME.pickNode(U.net, w[0], w[1], r);
			if (node) return { kind: 'node', point: [node.x, node.y], ref: { node: node.id } };
		}
		if (R.snapLot) {
			const c = lotCornerSnap(U.model, w, r, null);
			if (c) return { kind: 'corner', point: c, ref: { x: c[0], y: c[1] } };
		}
		if (R.snapEdge) {
			const edgeR = Math.max(r, 1.2);
			const W = U.model.mapW, H = U.model.mapH;
			const dists = [w[0], w[1], W - w[0], H - w[1]];
			const k = dists.indexOf(Math.min(...dists));
			if (dists[k] <= edgeR) {
				const p = k === 0 ? [0, w[1]] : k === 1 ? [w[0], 0] : k === 2 ? [W, w[1]] : [w[0], H];
				const existing = U.net.nodes.find((n) => n.extern && Math.hypot(n.x - p[0], n.y - p[1]) < 0.3);
				if (existing) return { kind: 'node', point: [existing.x, existing.y], ref: { node: existing.id } };
				return { kind: 'extern', point: p, ref: { x: p[0], y: p[1], extern: true } };
			}
		}
		if (R.snapSeg) {
			const hit = pickSeg(U, w[0], w[1], r);
			if (hit && ME.canSplit(hit.seg)) return { kind: 'road', point: [hit.x, hit.y], ref: { [U.segKey]: hit.seg.id, t: hit.t } };
		}
		return free;
	}
	// 落点：吸附角度优先于线中间/自由点，但显式落在节点/城外连接点/地块角点上时以那个目标为准。结果带 angleSnap(画引导线用)。
	function snapPoint(U, w) {
		const base = snapPointBase(U, w);
		if (base.kind === 'node' || base.kind === 'extern' || base.kind === 'corner') return base;
		if (!U.pending || U.opts.shape !== 'line') return base;
		const ra = angleSnap(U, w);
		if (!ra) return base;
		// 射线刚好穿过另一条线：落在那条线上建T口。沿射线迭代两次，让落点贴近射线。
		if (U.opts.snapSeg) {
			let pt = ra.point;
			for (let i = 0; i < 2; i++) {
				const hit = pickSeg(U, pt[0], pt[1], U.r);
				if (!hit) break;
				const along = (hit.x - ra.origin[0]) * ra.dir[0] + (hit.y - ra.origin[1]) * ra.dir[1];
				pt = [ra.origin[0] + ra.dir[0] * along, ra.origin[1] + ra.dir[1] * along];
			}
			const hit = pickSeg(U, pt[0], pt[1], U.r);
			if (hit && ME.canSplit(hit.seg)) return { kind: 'road', point: [hit.x, hit.y], ref: { [U.segKey]: hit.seg.id, t: hit.t }, angleSnap: ra };
		}
		return { kind: 'free', point: ra.point, ref: { x: ra.point[0], y: ra.point[1] }, angleSnap: ra };
	}

	// ---- 拖动节点(第14条) ----
	// net 必须是"拖动开始时"的状态(界面传按下鼠标时的模型快照)：N0=节点原位置，曲线控制点取原位置。
	// 只对正好连着两条路的节点生效，候选线让两侧在节点处相切：
	//   两侧都是直线：两条路另一端 A、B 的连线；
	//   一直一曲：曲线控制点 到 直线另一端 的连线；
	//   两侧都是曲线：两个控制点的连线。
	// 拖节点时曲线控制点会跟着移动一半(moveNetNode)，候选线按"控制点移动后的位置"解，所以松手后两侧真的相切。
	// 返回 {point:[x,y], guides:[{a:[x,y], b:[x,y]}]}(鼠标离候选线不超过tol)，否则null。
	function dragNodeSnap(net, nodeId, w, tol) {
		const n = ME.nodeOf(net, nodeId);
		const roads = n ? ME.roadsAt(net, nodeId) : [];
		if (!n || roads.length !== 2 || roads[0] === roads[1]) return null;
		const sides = roads.map((r) => {
			if (r.ctrl) return { curve: true, p: [r.ctrl[0], r.ctrl[1]] };
			const o = ME.nodeOf(net, r.a === nodeId ? r.b : r.a);
			return o ? { curve: false, p: [o.x, o.y] } : null;
		});
		if (!sides[0] || !sides[1]) return null;
		const N0 = [n.x, n.y];
		const project = (a, b) => {   // w在直线ab上的垂足
			const dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy;
			if (l2 < 1e-12) return null;
			const f = ((w[0] - a[0]) * dx + (w[1] - a[1]) * dy) / l2;
			return [a[0] + dx * f, a[1] + dy * f];
		};
		// 控制点在节点移到N时的位置
		const moved = (p, N) => [p[0] + (N[0] - N0[0]) / 2, p[1] + (N[1] - N0[1]) / 2];
		let N = null, a = null, b = null;
		if (!sides[0].curve && !sides[1].curve) { a = sides[0].p; b = sides[1].p; N = project(a, b); }
		else if (sides[0].curve && sides[1].curve) {
			// 两个控制点一起平移(N-N0)/2，连线方向不变：N落在过 2*P1-N0、方向 P2-P1 的直线上。
			const q = [2 * sides[0].p[0] - N0[0], 2 * sides[0].p[1] - N0[1]];
			N = project(q, [q[0] + sides[1].p[0] - sides[0].p[0], q[1] + sides[1].p[1] - sides[0].p[1]]);
			if (N) { a = moved(sides[0].p, N); b = moved(sides[1].p, N); }
		} else {
			const straight = sides[0].curve ? sides[1] : sides[0], curve = sides[0].curve ? sides[0] : sides[1];
			// N 在 直线另一端A 到 控制点P(N) 的连线上，而 P(N)=P0+(N-N0)/2 又跟着N动。
			// 共线条件 cross(N-A, P(N)-A)=0 展开后二次项正好消掉，是一条直线：cross(N, D) = cross(A, C)，
			// 其中 C=P0-N0/2-A，D=C+A/2；方向是D，过点 k*(Dy,-Dx)/|D|²。
			const A = straight.p, P0 = curve.p;
			const C = [P0[0] - N0[0] / 2 - A[0], P0[1] - N0[1] / 2 - A[1]], D = [C[0] + A[0] / 2, C[1] + A[1] / 2];
			const d2 = D[0] * D[0] + D[1] * D[1];
			if (d2 > 1e-12) {
				const k = (A[0] * C[1] - A[1] * C[0]) / d2, q = [k * D[1], -k * D[0]];
				N = project(q, [q[0] + D[0], q[1] + D[1]]);
			}
			if (N) { a = straight.p; b = moved(curve.p, N); }
		}
		if (!N || Math.hypot(N[0] - w[0], N[1] - w[1]) > tol) return null;
		return { point: N, guides: [{ a, b }] };
	}

	// ---- 拖动曲线控制点(第15条) ----
	// 曲线两端的节点上如果还连着别的路，控制点吸到那条路在该节点处切线的延长线上(直路=路的方向，弯路=它的控制点到节点的方向)，
	// 这样曲线从那条路平滑地接出去；两端都有时两条延长线都是候选，靠近交点时吸到交点。两端都没连别的路=不吸附。
	// 返回 {point, guides:[{origin,dir}], both}，否则null。
	function dragCtrlSnap(net, road, w, tol) {
		const ends = [ME.nodeOf(net, road.a), ME.nodeOf(net, road.b)];
		if (!ends[0] || !ends[1]) return null;
		const rays = ends.map((n) => extensionRays(net, n, road));
		if (!rays[0].length && !rays[1].length) return null;
		// 交点优先(两端同时相切)
		let cross = null;
		for (const A of rays[0]) for (const B of rays[1]) {
			const pt = rayCross(A, B);
			if (!pt) continue;
			const d = Math.hypot(pt[0] - w[0], pt[1] - w[1]);
			if (d <= tol * 1.5 && (!cross || d < cross.d)) cross = { d, pt, A, B };
		}
		if (cross) return { point: cross.pt, guides: [{ origin: cross.A.origin, dir: cross.A.dir }, { origin: cross.B.origin, dir: cross.B.dir }], both: true };
		let best = null;
		for (const L of rays[0].concat(rays[1])) {
			const hit = onRay(L, w);
			if (hit && hit.dist <= tol && (!best || hit.dist < best.dist)) best = { L, dist: hit.dist, point: hit.point };
		}
		return best ? { point: best.point, guides: [{ origin: best.L.origin, dir: best.L.dir }], both: false } : null;
	}

	// ---- 绿化区顶点 ----
	// opts: {node, road, lot, green, tnode, tconn} 六个开关：道路节点 / 道路(吸到路边线：中心线向鼠标这一侧偏半个路宽) /
	//       地块角点 / 已有绿化区顶点 / 线路节点 / 线路(吸到中心线)。
	// exclude: {greenId, index}=正在拖的那个顶点(不吸自己)。点类候选优先于线类候选；同类取最近的。
	// 返回 {kind:'node'|'lot'|'green'|'tnode'|'road'|'tconn'|'free', point:[x,y]}。
	function greenSnap(model, w, opts, r, exclude) {
		let best = null;
		const consider = (kind, x, y) => { const d = Math.hypot(x - w[0], y - w[1]); if (d <= r && (!best || d < best.d)) best = { kind, d, point: [x, y] }; };
		if (opts.node) for (const n of model.nodes) consider('node', n.x, n.y);
		if (opts.lot) {
			const c = lotCornerSnap(model, w, r, null);
			if (c) consider('lot', c[0], c[1]);
			// 地块缩进后的角点(界面上画出来的那个矩形的角)：绿化区贴的是这条边。
			for (const rc of ME.lotRects(model)) { if (w[0] < rc.x0 - r || w[0] > rc.x1 + r || w[1] < rc.y0 - r || w[1] > rc.y1 + r) continue; for (const q of rc.corners) consider('lot', q[0], q[1]); }
		}
		if (opts.green) {
			for (const g of model.greens || []) g.pts.forEach((p, i) => { if (!(exclude && exclude.greenId === g.id && exclude.index === i)) consider('green', p[0], p[1]); });
		}
		const tv = ME.transitView ? ME.transitView(model) : null;
		if (opts.tnode && tv) for (const n of tv.nodes) consider('tnode', n.x, n.y);
		if (best) return { kind: best.kind, point: best.point };
		if (opts.road) {
			for (const road of model.roads) {
				const g = ME.roadGeom(model, road), hw = ME.roadWidth(road) / 2, pad = hw + r;
				if (!g || w[0] < g.x0 - pad || w[0] > g.x1 + pad || w[1] < g.y0 - pad || w[1] > g.y1 + pad) continue;
				const hit = ME.nearestOnRoad(model, road, w[0], w[1]);
				const f = ME.tangentAt(g.q, hit.t);
				if (!f) continue;
				// 路边线上的点：垂足沿法线向鼠标所在一侧偏半个路宽。
				const side = ((w[0] - hit.x) * -f[1] + (w[1] - hit.y) * f[0]) >= 0 ? 1 : -1;
				consider('road', hit.x - f[1] * hw * side, hit.y + f[0] * hw * side);
			}
		}
		if (opts.tconn && tv) {
			const hit = ME.pickRoad(tv, w[0], w[1], r);
			if (hit) consider('tconn', hit.x, hit.y);
		}
		return best ? { kind: best.kind, point: best.point } : { kind: 'free', point: [w[0], w[1]] };
	}

	ME.ANGLE_SNAP_DEG = ANGLE_SNAP_DEG;
	ME.CTRL_LINE_TOL = CTRL_LINE_TOL;
	ME.lotCornerSnap = lotCornerSnap;
	ME.angleSnap = angleSnap;
	ME.ctrlSnap = ctrlSnap;
	ME.snapPointBase = snapPointBase;
	ME.snapPoint = snapPoint;
	ME.extensionRays = extensionRays;
	ME.dragNodeSnap = dragNodeSnap;
	ME.dragCtrlSnap = dragCtrlSnap;
	ME.greenSnap = greenSnap;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
