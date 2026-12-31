// 地块(lot)：由两个基准点A、B和一个带符号的深度决定一个矩形(A→B为一条边，深度沿其法线方向伸出)。
// 基准点 a/b = 节点id(数字)，或者 {road, t}(落在某条路中间的点：跟着这条路走，路被切开/删掉时自动换算，见 remapLotAnchors/releaseLotAnchors)。
//   所以地块的一条边可以只占一条路的一部分，角点不必在路口上。
// 四条边各自沿着哪些路是按几何自动检测的(describeLot)：一条边被若干条共线的直路完整盖住就算临街，
//   这些路可以比边长(边只占路的一部分)，也可以是首尾相连的几段。
// 模型：{id, a, b, depth, area, margin:[西,东,北,南]各项null=自动, frontRoad?:[西,东,北,南]各项=路id|null, presets:[{id,modId,name?,dir,x0,x1,y0,y1}]}。
//   一条边可以由几段首尾相连、共线的直路组成(中间隔着路网节点)；游戏里每条边只能登记一条路，frontRoad[方向]=登记哪一段(null/缺省=最长的一段)。
//   preset.name=给玩家看的名字(车站名，可空)。导出格式见 Source/Basic/map/roadnet_file.md。依赖 model.js、roadnet.js。
// 方向标签必须和Core(Lot::SetPosition 4节点版)一致：先把4个角按相对中心的atan2(y,x)降序排序得到n0..n3，
//   西=边(n3,n0)  东=边(n1,n2)  北=边(n2,n3)  南=边(n0,n1)；margin/boundary都按这个标签(0西1东2北3南)。
(function (root) {
	const ME = root.ME = root.ME || {};

	const AREAS = [
		'AREA_RESIDENCE_HIGH', 'AREA_RESIDENCE_MIDDLE', 'AREA_RESIDENCE_LOW',
		'AREA_COMMERCE_HIGH', 'AREA_COMMERCE_MIDDLE', 'AREA_COMMERCE_LOW',
		'AREA_INDUSTRY_HIGH', 'AREA_INDUSTRY_MIDDLE', 'AREA_INDUSTRY_LOW',
		'AREA_OFFICE_HIGH', 'AREA_OFFICE_MIDDLE', 'AREA_OFFICE_LOW',
		'AREA_TEST', 'AREA_PLACEHOLDER',
	];
	const DIRECTION_NAMES = ['西', '东', '北', '南'];
	const END_EPS = 0.06;
	const W = ME.W;

	// 高度比较容差，和ME.HEIGHT_EPS(terrain.js)/Core的kHeightEps同值；lots.js在terrain.js之前被测试单独加载时也能用。
	const heightEps = () => (ME.HEIGHT_EPS !== undefined ? ME.HEIGHT_EPS : 1e-5);

	// 基准点引用是不是"路中间的点" {road, t}。
	const isRoadRef = (ref) => ref !== null && typeof ref === 'object';
	const sameRef = (p, q) => (isRoadRef(p) ? isRoadRef(q) && p.road === q.road && Math.abs(p.t - q.t) < 1e-9 : p === q);
	// 解析基准点：{x, y, z, node(节点对象|null), road(路对象|null), t}；节点/路已不存在返回null。
	// 路中间的点：位置=路在参数t处的点，高度按两端节点线性插值(能当地块边界的路本来就是水平的)。
	function lotAnchor(model, ref) {
		if (isRoadRef(ref)) {
			const r = ME.roadOf(model, ref.road);
			const a = r && ME.nodeOf(model, r.a), b = r && ME.nodeOf(model, r.b);
			if (!a || !b) return null;
			const p = ME.evalQuad(ME.quadOf(model, r), ref.t);
			return { x: p[0], y: p[1], z: (a.z || 0) + ((b.z || 0) - (a.z || 0)) * ref.t, node: null, road: r, t: ref.t };
		}
		const n = ME.nodeOf(model, ref);
		return n ? { x: n.x, y: n.y, z: n.z || 0, node: n, road: null, t: 0 } : null;
	}

	// 地块高度z：两个基准点z的均值(游戏里Lot::z取各角z均值，4个角z相同)。基准点不存在返回0。
	function lotZ(model, lot) {
		const a = lotAnchor(model, lot.a), b = lotAnchor(model, lot.b);
		if (!a || !b) return 0;
		return (a.z + b.z) / 2;
	}

	// 矩形4个角(A, B, B+n*d, A+n*d)；depth带符号。每个角 [x, y, z]，z=地块高度(lotZ)。
	function lotCorners(model, lot) {
		const a = lotAnchor(model, lot.a), b = lotAnchor(model, lot.b);
		if (!a || !b) return null;
		const dx = b.x - a.x, dy = b.y - a.y;
		const len = Math.hypot(dx, dy);
		if (len < 1e-6 || Math.abs(lot.depth) < 1e-6) return null;
		const nx = -dy / len * lot.depth, ny = dx / len * lot.depth;
		const z = lotZ(model, lot);
		return [[a.x, a.y, z], [b.x, b.y, z], [b.x + nx, b.y + ny, z], [a.x + nx, a.y + ny, z]];
	}

	// 按Core的顺序排序，返回 {nodes:[n0..n3], edges:{0:[p,q],1:..,2:..,3:..}}。
	function orderCorners(corners) {
		let cx = 0, cy = 0;
		for (const c of corners) { cx += c[0]; cy += c[1]; }
		cx /= 4; cy /= 4;
		const nodes = corners.slice().sort((p, q) => Math.atan2(q[1] - cy, q[0] - cx) - Math.atan2(p[1] - cy, p[0] - cx));
		return { nodes, edges: { 0: [nodes[3], nodes[0]], 1: [nodes[1], nodes[2]], 2: [nodes[2], nodes[3]], 3: [nodes[0], nodes[1]] } };
	}

	// 能当地块边界的路：直线的平地/地形贴合路面路、导出后只有1段(Core的边界Road是单条Road)、水平(两端z差<=HEIGHT_EPS)；
	// 地块和路不同高就不算相邻：给了zLot时路的高度还要等于zLot。
	function isBoundaryRoad(model, r, roadPieces, zLot) {
		if ((r.type !== 'ground' && r.type !== 'fit') || r.ctrl) return false;
		const pieces = roadPieces.get(r.id);
		if (!pieces || pieces.length !== 1) return false;
		const a = ME.nodeOf(model, r.a), b = ME.nodeOf(model, r.b);
		if (!a || !b) return false;
		if (Math.abs((a.z || 0) - (b.z || 0)) > heightEps()) return false;
		if (zLot !== undefined && Math.abs((a.z || 0) - zLot) > heightEps()) return false;
		return true;
	}
	// 把线段 p→q 完整盖住的直路：路的两端都在这条线段所在的直线上(偏差<END_EPS)，沿线投影连起来没有缺口地盖住整条线段。
	// 路可以伸出线段两头(线段只占路的一部分)，也可以是首尾相连的几段。accept(road)筛路。
	// 返回按沿线顺序的 [{road, s0, s1}](s=沿p→q的距离，已夹到[0,L]；s1-s0=这条路盖住的长度)，盖不住返回null。
	function coverChain(model, p, q, accept) {
		const dx = q[0] - p[0], dy = q[1] - p[1], L = Math.hypot(dx, dy);
		if (L < 1e-9) return null;
		const ux = dx / L, uy = dy / L, items = [];
		for (const r of model.roads) {
			if (r.ctrl || r.a === r.b) continue;
			const a = ME.nodeOf(model, r.a), b = ME.nodeOf(model, r.b);
			if (!a || !b) continue;
			const ax = a.x - p[0], ay = a.y - p[1], bx = b.x - p[0], by = b.y - p[1];
			if (Math.abs(ay * ux - ax * uy) > END_EPS || Math.abs(by * ux - bx * uy) > END_EPS) continue;
			let s0 = ax * ux + ay * uy, s1 = bx * ux + by * uy;
			if (s0 > s1) { const t = s0; s0 = s1; s1 = t; }
			if (s1 < END_EPS || s0 > L - END_EPS || !accept(r)) continue;
			items.push({ road: r, s0: Math.max(0, s0), s1: Math.min(L, s1) });
		}
		items.sort((m, n) => m.s0 - n.s0);
		const chain = [];
		let cur = 0;
		for (const it of items) {
			if (it.s0 > cur + END_EPS) return null;
			if (it.s1 <= cur + END_EPS) continue;   // 被前面的路完全盖住的重复路
			chain.push(it); cur = it.s1;
		}
		return chain.length && cur >= L - END_EPS ? chain : null;
	}
	// 这条边(edge=[p,q])上的边界路：把它完整盖住的若干条边界路(一条也算)，按沿边顺序；没有返回null。
	// 数组上带一个不可枚举的 spans(和路一一对应的 {road, s0, s1})，frontRoadOf 用它挑"盖住最长的那段"。
	function boundaryChainFor(model, edge, roadPieces, zLot) {
		const spans = coverChain(model, edge[0], edge[1], (r) => isBoundaryRoad(model, r, roadPieces, zLot));
		if (!spans) return null;
		const chain = spans.map((s) => s.road);
		Object.defineProperty(chain, 'spans', { value: spans, enumerable: false });
		return chain;
	}
	// 一条边登记在哪一段路名下：lot.frontRoad[d]指定且在链里就用它，否则取盖住这条边最长的一段。
	function frontRoadOf(model, lot, d, chain) {
		if (!chain || !chain.length) return null;
		const want = lot.frontRoad ? lot.frontRoad[d] : null;
		if (want !== null && want !== undefined) { const hit = chain.find((r) => r.id === want); if (hit) return hit; }
		const cover = (i) => (chain.spans ? chain.spans[i].s1 - chain.spans[i].s0 : ME.roadLength(model, chain[i]));
		let best = chain[0], bl = cover(0);
		for (let i = 1; i < chain.length; i++) { const l = cover(i); if (l > bl + 1e-9) { best = chain[i]; bl = l; } }
		return best;
	}
	// (兼容旧接口)这条边登记的那条路，没有返回null。
	function boundaryRoadFor(model, edge, roadPieces, zLot) {
		const chain = boundaryChainFor(model, edge, roadPieces, zLot);
		return chain ? frontRoadOf(model, {}, 0, chain) : null;
	}

	function inRect(x, y, nodes) {
		// 凸四边形，叉积同号。
		let sign = 0;
		for (let i = 0; i < 4; i++) {
			const p = nodes[i], q = nodes[(i + 1) % 4];
			const cross = (q[0] - p[0]) * (y - p[1]) - (q[1] - p[1]) * (x - p[0]);
			if (Math.abs(cross) < 1e-9) continue;
			const s = cross > 0 ? 1 : -1;
			if (sign === 0) sign = s; else if (s !== sign) return false;
		}
		return true;
	}

	// 地块覆盖的element里不可建造的个数(3x3邻域高度极差>=HEIGHT_EPS，和游戏的construction标记一致；高度本身不一定是0)。
	function nonBuildableCount(terrain, corners) {
		if (!terrain) return 0;
		const xs = corners.map((c) => c[0]), ys = corners.map((c) => c[1]);
		const x0 = Math.floor(Math.min(...xs)), x1 = Math.ceil(Math.max(...xs));
		const y0 = Math.floor(Math.min(...ys)), y1 = Math.ceil(Math.max(...ys));
		const nodes = orderCorners(corners).nodes;
		let bad = 0;
		for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
			if (!inRect(x + 0.5, y + 0.5, nodes)) continue;
			if (terrain.countNonBuildable(x, y, x + 1, y + 1) > 0) bad++;
		}
		return bad;
	}

	// ---- 建地块的强制规则 ----
	// 1) 前两次点击选的两个基准点a、b(节点，或路中间的点)之间必须整条沿着直线路(一条路或它的一部分，或首尾相连的几段)，而且每段：
	//    平地路(ground)：两端高度相同，并且都等于该处地形高度(TERRAIN_MATCH_EPS)；
	//    地形贴合路面(fit)：两端高度相同(地形会被拉到路面上，不要求等于现有地形)。
	//    其他类型(路面贴合地形/隧道口/隧道/桥)或曲线路都不行。地块高度=这条路的高度。
	// 2) 建好后把地块"足迹"抹平到这个高度(flattenLotTerrain)；足迹被锁定(lotLockMask)，之后任何笔刷/一键整理都不改它。
	// AREA_PLACEHOLDER(占位分区)不受这些约束(它本来就允许放在非平地上)。
	const TERRAIN_MATCH_EPS = 1e-4;
	const ROAD_TYPE_NAMES = { ground: '平地', hug: '路面贴合地形', fit: '地形贴合路面', mouth: '隧道口', tunnel: '隧道', bridge: '桥' };
	function lotBaseRoadCheck(model, terrain, aRef, bRef) {
		const A = lotAnchor(model, aRef), B = lotAnchor(model, bRef);
		if (!A || !B) return { error: '节点不存在' };
		if (Math.hypot(B.x - A.x, B.y - A.y) < 1e-9) return { error: '两个点重合' };
		const spans = coverChain(model, [A.x, A.y], [B.x, B.y], () => true);
		if (!spans) {
			// 两个点在同一条曲线路上(或者就是它的两端)：单独说明是曲线的问题。
			const on = (r, P) => P.road === r || (P.node && (r.a === P.node.id || r.b === P.node.id));
			if (model.roads.some((r) => r.ctrl && on(r, A) && on(r, B))) return { error: '这条路是曲线，地块的第一条边必须是直线路' };
			return { error: '这两点之间没有路：地块的第一条边必须整条都沿着路(一条路或它的一部分，或沿直线首尾相连的几段路)，请先画好路，再点这条边的两个端点' };
		}
		let z = null;
		for (const { road: r } of spans) {
			const na = ME.nodeOf(model, r.a), nb = ME.nodeOf(model, r.b), za = na.z || 0, zb = nb.z || 0;
			const typeName = ROAD_TYPE_NAMES[r.type] || r.type;
			if (r.type !== 'ground' && r.type !== 'fit') return { error: `这条路是"${typeName}"，地块的第一条边只能是"平地"路(两端高度=地形高度)或"地形贴合路面"的路` };
			if (Math.abs(za - zb) > heightEps()) return { error: `这条路两端高度不同(${za} / ${zb})，地块的第一条边必须两端等高` };
			if (z !== null && Math.abs(za - z) > heightEps()) return { error: `这条边上的几段路高度不一样(${z} / ${za})，地块的第一条边必须等高` };
			z = za;
			if (r.type === 'ground' && terrain) {
				const ta = terrain.sampleHeight(na.x, na.y), tb = terrain.sampleHeight(nb.x, nb.y);
				if (Math.abs(za - ta) > TERRAIN_MATCH_EPS || Math.abs(zb - tb) > TERRAIN_MATCH_EPS) {
					return { error: `这条平地路的端点高度(${za} / ${zb})和地形高度(${ta.toFixed(4)} / ${tb.toFixed(4)})不一致：平地路要两端都贴着地形，否则请改用"地形贴合路面"` };
				}
			}
		}
		return { road: spans[0].road, roads: spans.map((sp) => sp.road), z: (A.z + B.z) / 2 };
	}

	// 单位格[x,x+1]x[y,y+1]和凸四边形(nodes)面积是否有重叠(分离轴法；只是贴边/贴角不算)。
	function cellOverlapsQuad(x, y, nodes) {
		const EPS = 1e-9;
		const cell = [[x, y], [x + 1, y], [x + 1, y + 1], [x, y + 1]];
		const axes = [[1, 0], [0, 1]];
		for (let i = 0; i < 4; i++) { const p = nodes[i], q = nodes[(i + 1) % 4]; axes.push([-(q[1] - p[1]), q[0] - p[0]]); }
		for (const [ax, ay] of axes) {
			let a0 = Infinity, a1 = -Infinity, b0 = Infinity, b1 = -Infinity;
			for (const p of cell) { const d = p[0] * ax + p[1] * ay; if (d < a0) a0 = d; if (d > a1) a1 = d; }
			for (const p of nodes) { const d = p[0] * ax + p[1] * ay; if (d < b0) b0 = d; if (d > b1) b1 = d; }
			const scale = Math.hypot(ax, ay) || 1;
			if (a1 <= b0 + EPS * scale || b1 <= a0 + EPS * scale) return false;
		}
		return true;
	}

	// 地块足迹：和地块矩形有重叠的每个格子(哪怕只擦到一角，格心在外面)，各自取3x3邻域(外扩一圈)——
	// 游戏的可建设判断看3x3邻域，这些格子要可建设，它们的邻居也得同高；格子的地表还用到右/下邻格的顶点高度。返回地形下标数组。
	function lotFootprint(terrain, corners) {
		const xs = corners.map((c) => c[0]), ys = corners.map((c) => c[1]);
		const x0 = Math.floor(Math.min(...xs)), x1 = Math.ceil(Math.max(...xs));
		const y0 = Math.floor(Math.min(...ys)), y1 = Math.ceil(Math.max(...ys));
		const nodes = orderCorners(corners).nodes;
		const out = new Set();
		for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
			if (!cellOverlapsQuad(x, y, nodes)) continue;
			for (let oy = -1; oy <= 1; oy++) for (let ox = -1; ox <= 1; ox++) {
				const nx = x + ox, ny = y + oy;
				if (terrain.inside(nx, ny)) out.add(ny * terrain.w + nx);
			}
		}
		return Array.from(out);
	}

	// 所有地块(占位分区除外)的足迹并集，Uint8Array(1=锁定)；没有任何锁定格返回null。excludeLotId：不算这块(建它时抹平要避开"别的"地块)。
	function lotLockMask(model, terrain, excludeLotId) {
		let mask = null;
		for (const lot of model.lots) {
			if (lot.id === excludeLotId || lot.area === 'AREA_PLACEHOLDER') continue;
			const corners = lotCorners(model, lot);
			if (!corners) continue;
			for (const i of lotFootprint(terrain, corners)) {
				if (!mask) mask = new Uint8Array(terrain.w * terrain.h);
				mask[i] = 1;
			}
		}
		return mask;
	}

	// 把地块足迹抹平到地块高度(跳过locked里的格子)。调用方包在terrain.beginStroke/endStroke里。返回改了多少格。
	function flattenLotTerrain(terrain, model, lot, locked) {
		const corners = lotCorners(model, lot);
		if (!corners) return 0;
		const z = corners[0][2];
		let changed = 0;
		for (const i of lotFootprint(terrain, corners)) {
			if (locked && locked[i]) continue;
			if (terrain.setHeight(i, z)) changed++;
		}
		return changed;
	}

	// a、b：基准点引用(节点id 或 {road, t})。
	function addLot(model, a, b, depth, area) {
		const own = (ref) => (isRoadRef(ref) ? { road: ref.road, t: ref.t } : ref);
		const lot = { id: model.nextId++, a: own(a), b: own(b), depth, area: area || 'AREA_RESIDENCE_HIGH', margin: [null, null, null, null], presets: [] };
		model.lots.push(lot);
		return lot;
	}

	// 路(roadId)在参数t处被切成两段(前半段还叫roadId，后半段是secondId，切点是节点nodeId)：挂在这条路上的基准点跟着换算。
	// 正好落在切点上的改成挂在新节点上。roadnet.js 的 splitRoadAt 切完后调。
	function remapLotAnchors(model, roadId, t, secondId, nodeId) {
		const first = ME.roadOf(model, roadId), second = ME.roadOf(model, secondId);
		const total = (first ? ME.roadLength(model, first) : 0) + (second ? ME.roadLength(model, second) : 0);
		for (const lot of model.lots) {
			for (const key of ['a', 'b']) {
				const ref = lot[key];
				if (!isRoadRef(ref) || ref.road !== roadId) continue;
				if (Math.abs(ref.t - t) * total < END_EPS) lot[key] = nodeId;
				else if (ref.t < t) lot[key] = { road: roadId, t: ref.t / t };
				else lot[key] = { road: secondId, t: (ref.t - t) / (1 - t) };
			}
		}
	}
	// 这些路马上要被删掉：挂在它们上面的基准点原地变成一个独立节点(地块留在原处；之后再画一条路穿过这个节点，地块就又接回去了)。
	// 必须在真正删路之前调(删了就算不出位置了)。
	function releaseLotAnchors(model, roadIds) {
		for (const lot of model.lots) {
			for (const key of ['a', 'b']) {
				const ref = lot[key];
				if (!isRoadRef(ref) || !roadIds.has(ref.road)) continue;
				const p = lotAnchor(model, ref);
				if (p) lot[key] = ME.addNode(model, p.x, p.y, false, p.z).id;
			}
		}
	}
	// 基准点引用还有效吗(节点/路还在)。
	function lotRefsValid(model, lot) { return !!lotAnchor(model, lot.a) && !!lotAnchor(model, lot.b); }

	// 自动margin和边界信息。返回 {corners, ordered, directions:[{name, road(登记的那条)|null, roads(这条边跨的全部路), auto, margin, custom}]}
	// 自动缩进=这条边上最宽那条路的半宽。
	function describeLot(model, lot, roadPieces) {
		const corners = lotCorners(model, lot);
		if (!corners) return null;
		const ordered = orderCorners(corners);
		const directions = [];
		for (let d = 0; d < 4; d++) {
			const roads = (roadPieces ? boundaryChainFor(model, ordered.edges[d], roadPieces, corners[0][2]) : null) || [];
			const road = frontRoadOf(model, lot, d, roads);
			let auto = 0;
			for (const r of roads) auto = Math.max(auto, ME.roadWidth(r) / 2);
			const custom = lot.margin && lot.margin[d] !== null && lot.margin[d] !== undefined ? lot.margin[d] : null;
			directions.push({ name: DIRECTION_NAMES[d], road, roads, auto, margin: custom !== null ? custom : auto, custom });
		}
		return { corners, ordered, directions };
	}

	// 扣掉四向缩进后的内矩形4个角(按n0..n3的顺序)。margin=[西,东,北,南]，都是数。缩进吃光时返回null。
	function insetCorners(corners, margin) {
		const [n0, n1, n2] = orderCorners(corners).nodes;
		const l1 = Math.hypot(n1[0] - n0[0], n1[1] - n0[1]), l2 = Math.hypot(n2[0] - n1[0], n2[1] - n1[1]);
		if (l1 < 1e-9 || l2 < 1e-9) return null;
		const [mw, me, mn, ms] = margin;
		if (l1 - mw - me <= 0.01 || l2 - mn - ms <= 0.01) return null;
		const ux = (n1[0] - n0[0]) / l1, uy = (n1[1] - n0[1]) / l1, vx = (n2[0] - n1[0]) / l2, vy = (n2[1] - n1[1]) / l2;
		const at = (b, su, sv) => [b[0] + ux * su + vx * sv, b[1] + uy * su + vy * sv];
		const nodes = orderCorners(corners).nodes;
		return [at(nodes[0], mw, ms), at(nodes[1], -me, ms), at(nodes[2], -me, -mn), at(nodes[3], mw, -mn)];
	}


	// ===================== 园区/建筑预设(preset) =====================
	// 预设=手动指定的Assign结果：{id, modId, dir, x0,x1,y0,y1}。矩形在lot"本地坐标系"里：缩进后的内矩形，原点=西北角、x向东、y向南
	// (和Core Lot::GetPosition约定一致)，dir=矩形贴靠的那条有路的边(0西1东2北3南，指矩形所在子地块的那一侧)。
	// 下面的pool模拟器逐行对应 Source/Dependence/map/general_geometry.cpp 的 Lot::RequestPlacement/SplitWithPath/SplitPlain，
	// 数值常量也必须一致：小路宽 PATH_WIDTH(=(0.3+0.2)*2=1)、MIN_LOT_EXTENT=3(30m，2026-12-08从2改)、minGap=小路宽+MIN_LOT_EXTENT=4。
	const PATH_HALF = 0.5, MIN_LOT_EXTENT = 3, MIN_GAP = 2 * PATH_HALF + MIN_LOT_EXTENT;
	const RECT_EPS = 1e-2;
	// 子块 {x0,y0,x1,y1, road:[西,东,北,南]各bool}，都在顶层lot本地坐标系里。
	const hasAnyRoad = (r) => r.road[0] || r.road[1] || r.road[2] || r.road[3];
	const rw = (r) => r.x1 - r.x0, rh = (r) => r.y1 - r.y0;

	// 内矩形的本地坐标系：origin=西北角(世界坐标)，ex=向东单位向量，ey=向南单位向量，W/H=内矩形尺寸，road=四边是否有路。
	function lotFrame(model, lot, roadPieces) {
		const info = describeLot(model, lot, roadPieces);
		if (!info) return null;
		const margin = info.directions.map((d) => d.margin);
		const [n0, n1, n2, n3] = info.ordered.nodes;
		const l1 = Math.hypot(n2[0] - n3[0], n2[1] - n3[1]), l2 = Math.hypot(n0[0] - n3[0], n0[1] - n3[1]);
		const W = l1 - margin[0] - margin[1], H = l2 - margin[2] - margin[3];
		if (W <= 0.05 || H <= 0.05) return null;
		const ex = [(n2[0] - n3[0]) / l1, (n2[1] - n3[1]) / l1], ey = [(n0[0] - n3[0]) / l2, (n0[1] - n3[1]) / l2];
		const origin = [n3[0] + ex[0] * margin[0] + ey[0] * margin[2], n3[1] + ex[1] * margin[0] + ey[1] * margin[2]];
		return { origin, ex, ey, W, H, road: info.directions.map((d) => !!d.road) };
	}
	const localToWorld = (f, x, y) => [f.origin[0] + f.ex[0] * x + f.ey[0] * y, f.origin[1] + f.ex[1] * x + f.ey[1] * y];
	const worldToLocal = (f, wx, wy) => {
		const dx = wx - f.origin[0], dy = wy - f.origin[1];
		return [dx * f.ex[0] + dy * f.ex[1], dx * f.ey[0] + dy * f.ey[1]];
	};

	// 沿一条线切一刀(带小路)。alongX=true：切割线垂直于X轴(两端落在北/南边)，coord是相对r.x0的位置；否则垂直于Y轴(两端落在西/东边)。
	// 返回 {lower, upper} 或 null(Core里SplitWithPath返回空pathRoad)。
	function splitWithPath(r, alongX, coord) {
		const extent = alongX ? rw(r) : rh(r);
		if (coord - PATH_HALF < 0 || coord + PATH_HALF > extent) return null;
		const endA = alongX ? 2 : 0, endB = alongX ? 3 : 1;
		if (!r.road[endA] && !r.road[endB]) return null;   // 两端都没有已有路可连，拒绝产生孤岛小路
		const lowKeep = alongX ? 0 : 2, upKeep = alongX ? 1 : 3, lowPath = alongX ? 1 : 3, upPath = alongX ? 0 : 2;
		let lower, upper;
		if (alongX) {
			lower = { x0: r.x0, y0: r.y0, x1: r.x0 + coord - PATH_HALF, y1: r.y1, road: [false, false, false, false] };
			upper = { x0: r.x0 + coord + PATH_HALF, y0: r.y0, x1: r.x1, y1: r.y1, road: [false, false, false, false] };
		} else {
			lower = { x0: r.x0, y0: r.y0, x1: r.x1, y1: r.y0 + coord - PATH_HALF, road: [false, false, false, false] };
			upper = { x0: r.x0, y0: r.y0 + coord + PATH_HALF, x1: r.x1, y1: r.y1, road: [false, false, false, false] };
		}
		if (rw(lower) < MIN_LOT_EXTENT || rh(lower) < MIN_LOT_EXTENT || rw(upper) < MIN_LOT_EXTENT || rh(upper) < MIN_LOT_EXTENT) return null;
		for (const e of [endA, endB]) { lower.road[e] = r.road[e]; upper.road[e] = r.road[e]; }
		lower.road[lowKeep] = r.road[lowKeep]; upper.road[upKeep] = r.road[upKeep];
		lower.road[lowPath] = true; upper.road[upPath] = true;
		return { lower, upper };
	}
	// 不带小路的普通一分为二，切割面上没有路。
	function splitPlain(r, alongX, coord) {
		const extent = alongX ? rw(r) : rh(r);
		if (coord < MIN_LOT_EXTENT || extent - coord < MIN_LOT_EXTENT) return null;
		const endA = alongX ? 2 : 0, endB = alongX ? 3 : 1;
		const lowKeep = alongX ? 0 : 2, upKeep = alongX ? 1 : 3;
		let lower, upper;
		if (alongX) {
			lower = { x0: r.x0, y0: r.y0, x1: r.x0 + coord, y1: r.y1, road: [false, false, false, false] };
			upper = { x0: r.x0 + coord, y0: r.y0, x1: r.x1, y1: r.y1, road: [false, false, false, false] };
		} else {
			lower = { x0: r.x0, y0: r.y0, x1: r.x1, y1: r.y0 + coord, road: [false, false, false, false] };
			upper = { x0: r.x0, y0: r.y0 + coord, x1: r.x1, y1: r.y1, road: [false, false, false, false] };
		}
		for (const e of [endA, endB]) { lower.road[e] = r.road[e]; upper.road[e] = r.road[e]; }
		lower.road[lowKeep] = r.road[lowKeep]; upper.road[upKeep] = r.road[upKeep];
		return { lower, upper };
	}

	// 对一块自由地(candidate)执行 RequestPlacement：rect=目标矩形(本地坐标，须完整落在candidate内)，dir=贴靠方向。
	// 成功返回 {placed, survivors}，失败返回 {error}。
	function requestPlacement(candidate, rect, dir) {
		if (!candidate.road[dir]) return { error: '这一侧没有路' };
		if (rect.x1 - rect.x0 < MIN_LOT_EXTENT - 1e-9 || rect.y1 - rect.y0 < MIN_LOT_EXTENT - 1e-9) return { error: `预设矩形太小(每边至少${MIN_LOT_EXTENT})` };
		let working = candidate;
		const survivors = [];
		const reproject = () => ({ xmin: rect.x0 - working.x0, xmax: rect.x1 - working.x0, ymin: rect.y0 - working.y0, ymax: rect.y1 - working.y0 });
		const keepSurvivor = (s) => { if (rw(s) >= MIN_LOT_EXTENT && rh(s) >= MIN_LOT_EXTENT && hasAnyRoad(s)) survivors.push(s); };
		const cutKeepLower = (alongX, coord) => { const res = splitWithPath(working, alongX, coord); if (!res) return false; keepSurvivor(res.upper); working = res.lower; return true; };
		const cutKeepUpper = (alongX, coord) => { const res = splitWithPath(working, alongX, coord); if (!res) return false; keepSurvivor(res.lower); working = res.upper; return true; };
		const plainSplit = (alongX, coord, keepLower, discardRest) => {
			const res = splitPlain(working, alongX, coord); if (!res) return false;
			const keep = keepLower ? res.lower : res.upper, rest = keepLower ? res.upper : res.lower;
			if (!discardRest) keepSurvivor(rest);
			working = keep; return true;
		};
		const depthAlongX = dir === 0 || dir === 1, touchesLowEnd = dir === 0 || dir === 2;
		let ok = true;
		{
			const p = reproject(), frontMin = depthAlongX ? p.ymin : p.xmin;
			if (frontMin >= MIN_GAP) ok = cutKeepUpper(!depthAlongX, frontMin - PATH_HALF);
		}
		if (ok) {
			const p = reproject(), frontMax = depthAlongX ? p.ymax : p.xmax, frontExtent = depthAlongX ? rh(working) : rw(working);
			if (frontExtent - frontMax >= MIN_GAP) ok = cutKeepLower(!depthAlongX, frontMax + PATH_HALF);
		}
		if (ok) {
			const p = reproject();
			const depthMin = depthAlongX ? p.xmin : p.ymin, depthMax = depthAlongX ? p.xmax : p.ymax, depthExtent = depthAlongX ? rw(working) : rh(working);
			const farRoad = working.road[dir ^ 1];
			if (touchesLowEnd) {
				if (depthExtent - depthMax >= MIN_GAP) {
					if (farRoad) plainSplit(depthAlongX, depthMax, true, false);
					else if (!cutKeepLower(depthAlongX, depthMax + PATH_HALF)) plainSplit(depthAlongX, depthMax, true, true);
				}
			} else if (depthMin >= MIN_GAP) {
				if (farRoad) plainSplit(depthAlongX, depthMin, false, false);
				else if (!cutKeepUpper(depthAlongX, depthMin - PATH_HALF)) plainSplit(depthAlongX, depthMin, false, true);
			}
		}
		if (!ok) return { error: '切分失败(小路两端都没有路可连，或剩余空间太窄)' };
		return { placed: working, survivors };
	}

	// 在pool里放一个预设矩形(同Map::PlacePresets)：找完整包含它的自由地(跨小路就找不到)，放成功返回 {pool, placed, parent}。
	function placePresetRect(pool, rect, dir) {
		const idx = pool.findIndex((c) => rect.x0 >= c.x0 - RECT_EPS && rect.x1 <= c.x1 + RECT_EPS && rect.y0 >= c.y0 - RECT_EPS && rect.y1 <= c.y1 + RECT_EPS);
		if (idx < 0) return { error: '预设矩形不在同一块自由地内(跨了小路，或和已有预设重叠)' };
		const res = requestPlacement(pool[idx], rect, dir);
		if (res.error) return res;
		const next = pool.slice(); next.splice(idx, 1);
		for (const s of res.survivors) next.push(s);
		return { pool: next, placed: res.placed, parent: pool[idx] };
	}

	// 按顺序重放一个lot的全部预设。返回 {frame, pool(最终), steps:[{placed|null, error|null}]}；某个预设失败就跳过它(pool不变)。
	function replayPresets(model, lot, roadPieces) {
		const frame = lotFrame(model, lot, roadPieces);
		if (!frame) return null;
		let pool = [{ x0: 0, y0: 0, x1: frame.W, y1: frame.H, road: frame.road.slice() }];
		const steps = [];
		for (const p of lot.presets || []) {
			const res = placePresetRect(pool, p, p.dir);
			if (res.error) { steps.push({ placed: null, error: res.error }); continue; }
			pool = res.pool;
			steps.push({ placed: res.placed, error: null });
		}
		return { frame, pool, steps };
	}

	// ---- 吸附(UI用，纯函数) ----
	// 沿路/进深坐标的强制吸附：离两端(子块边)不到minGap就吸到端点(Core里这种情况矩形本来就会被拉伸到那条边)，否则按0.5取整。
	function snapValue(v, lo, hi) {
		v = Math.max(lo, Math.min(hi, v));
		if (v - lo < MIN_GAP) return lo;
		if (hi - v < MIN_GAP) return hi;
		return Math.max(lo, Math.min(hi, Math.round(v * 2) / 2));
	}
	// 进深吸附：离对边不到minGap就吸到对边(整块吃满)，否则按0.5取整。
	function snapDepth(v, depthMax) {
		v = Math.max(0, Math.min(depthMax, v));
		if (depthMax - v < MIN_GAP) return depthMax;
		return Math.round(v * 2) / 2;
	}
	// 子块sub在dir这一侧的"沿路范围"和"进深范围"。
	function edgeSpan(sub, dir) {
		return dir <= 1 ? { lo: sub.y0, hi: sub.y1, depthMax: sub.x1 - sub.x0 } : { lo: sub.x0, hi: sub.x1, depthMax: sub.y1 - sub.y0 };
	}
	// 由沿路区间[a,b](本地坐标，a<b)和进深depth(从路边向内)得到矩形。
	function rectFromEdge(sub, dir, a, b, depth) {
		if (dir === 0) return { x0: sub.x0, x1: sub.x0 + depth, y0: a, y1: b };
		if (dir === 1) return { x0: sub.x1 - depth, x1: sub.x1, y0: a, y1: b };
		if (dir === 2) return { y0: sub.y0, y1: sub.y0 + depth, x0: a, x1: b };
		return { y0: sub.y1 - depth, y1: sub.y1, x0: a, x1: b };
	}
	// 本地坐标点(x,y)里pool中哪块自由地，没有返回-1。
	const poolIndexAt = (pool, x, y) => pool.findIndex((c) => x >= c.x0 && x <= c.x1 && y >= c.y0 && y <= c.y1);
	// 点(x,y)在子块里最近的有路的边(0西1东2北3南)，没有路返回-1。
	function nearestRoadEdge(sub, x, y) {
		const dist = [Math.abs(x - sub.x0), Math.abs(x - sub.x1), Math.abs(y - sub.y0), Math.abs(y - sub.y1)];
		let best = -1;
		for (let d = 0; d < 4; d++) if (sub.road[d] && (best < 0 || dist[d] < dist[best])) best = d;
		return best;
	}

	function addPreset(model, lot, dir, rect) {
		lot.presets = lot.presets || [];
		const preset = { id: model.nextId++, modId: '', dir, x0: rect.x0, x1: rect.x1, y0: rect.y0, y1: rect.y1 };
		lot.presets.push(preset);
		return preset;
	}

	function exportLots(model, terrain, output, roadPieces, warnings) {
		// 地块id→output.lots下标(不可枚举，不写进文件)：绿化区导出"每条边相邻的地块"时用；被跳过的地块没有下标。
		Object.defineProperty(output, 'lotIndexById', { value: new Map(), enumerable: false, configurable: true });
		for (const lot of model.lots) {
			const ref = [['lot', lot.id]];
			const info = describeLot(model, lot, roadPieces);
			if (!info) { W(warnings, ref, `地块${lot.id}的节点已不存在或深度为0，已跳过`); continue; }
			const boundary = {};
			const margin = [];
			let cx = 0, cy = 0;
			for (const c of info.corners) { cx += c[0] / 4; cy += c[1] / 4; }
			for (let d = 0; d < 4; d++) {
				const dir = info.directions[d];
				margin.push(dir.margin);
				if (dir.road) boundary[String(d)] = roadPieces.get(dir.road.id)[0];
				if (dir.roads.length > 1) {
					// 一条边跨了几段路：宽度不一样时自动缩进按最宽的算，窄的那段前面会多留一条空地。
					const widths = dir.roads.map((r) => ME.roadWidth(r));
					if (Math.max(...widths) - Math.min(...widths) > 1e-6) W(warnings, ref.concat(dir.roads.map((r) => ['road', r.id])), `地块${lot.id}${dir.name}边跨的几段路宽度不一样，缩进按最宽的算`);
					// 中间节点上不能有路伸进地块这一侧。
					const e = info.ordered.edges[d], mx = (e[0][0] + e[1][0]) / 2, my = (e[0][1] + e[1][1]) / 2;
					const inX = cx - mx, inY = cy - my, chainIds = new Set(dir.roads.map((r) => r.id));
					for (let k = 0; k + 1 < dir.roads.length; k++) {
						const r0 = dir.roads[k], r1 = dir.roads[k + 1];
						const mid = r0.a === r1.a || r0.a === r1.b ? r0.a : r0.b;
						const m = ME.nodeOf(model, mid);
						for (const r of ME.roadsAt(model, mid)) {
							if (chainIds.has(r.id)) continue;
							const o = r.ctrl ? { x: r.ctrl[0], y: r.ctrl[1] } : ME.nodeOf(model, r.a === mid ? r.b : r.a);
							if (o && (o.x - m.x) * inX + (o.y - m.y) * inY > 1e-6) W(warnings, [['lot', lot.id], ['road', r.id]], `地块${lot.id}${dir.name}边中间的节点${mid}上有路(路${r.id})伸进了地块`, [m.x, m.y]);
						}
					}
				}
			}
			// 地块边长不能被margin吃光。
			const [n0, n1, n2] = info.ordered.nodes;
			const len1 = Math.hypot(n1[0] - n0[0], n1[1] - n0[1]), len2 = Math.hypot(n2[0] - n1[0], n2[1] - n1[1]);
			if (len1 - margin[0] - margin[1] <= 0.05 || len2 - margin[2] - margin[3] <= 0.05) {
				W(warnings, ref, `地块${lot.id}的缩进把地块吃光了，已跳过`);
				continue;
			}
			// 游戏里地块(缩进后)任一条边小于MIN_LOT_EXTENT(30m)就直接不要：不按权重填建筑，预设也放不下。
			const shortSide = Math.min(len1 - margin[0] - margin[1], len2 - margin[2] - margin[3]);
			if (shortSide < MIN_LOT_EXTENT - 1e-6) W(warnings, ref, `地块${lot.id}有一条边只有${(shortSide * 10).toFixed(1)}m(缩进后)，不到${MIN_LOT_EXTENT * 10}m，游戏里这块地不会放建筑`);
			const bad = lot.area === 'AREA_PLACEHOLDER' ? 0 : nonBuildableCount(terrain, info.corners);   // 占位分区不检查可建设性(允许放在非平地上)
			if (bad > 0) W(warnings, ref, `地块${lot.id}有${bad}个格子不是可建设区域(自身或3×3邻域内高度不平，或贴着地图边缘)，建筑会悬空或被埋进地里；可以用地形的"抹平"笔刷把地块下抹成同一高度`);
			const na = lotAnchor(model, lot.a), nb = lotAnchor(model, lot.b);
			if (Math.abs(na.z - nb.z) > heightEps()) W(warnings, ref, `地块${lot.id}的两个基准点高度不一致(${na.z} / ${nb.z})，地块按平均高度放置`);
			// 四条边都没有沿着路：游戏里这块地上的建筑没有出入口(占位分区本来就可以不靠路)。
			if (lot.area !== 'AREA_PLACEHOLDER' && info.directions.every((dd) => !dd.road)) W(warnings, ref, `地块${lot.id}没有任何一条边沿着路(边要整条落在直线的"平地"或"地形贴合路面"路上，而且和地块等高)，游戏里这块地上的建筑接不到路`);
			output.lots.push({
				corners: info.corners.map((c) => [c[0], c[1], c[2]]),
				margin, boundary, area: lot.area,
			});
			output.lotIndexById.set(lot.id, output.lots.length - 1);
			const replay = (lot.presets && lot.presets.length) ? replayPresets(model, lot, roadPieces) : null;
			if (replay) {
				output.presets = output.presets || [];
				lot.presets.forEach((p, i) => {
					const step = replay.steps[i], pref = [['preset', p.id], ['lot', lot.id]];
					if (!step.placed) { W(warnings, pref, `地块${lot.id}的预设${p.id}无效：${step.error}，已跳过`); return; }
					if (!p.modId) W(warnings, pref, `地块${lot.id}的预设${p.id}还没有填id(游戏里会按这块地的分区权重随机放一栋建筑；占位分区则只占位)`);
					const entry = { lot: output.lots.length - 1, id: p.modId || '', direction: p.dir, rect: [p.x0, p.x1, p.y0, p.y1] };
					if (p.name) entry.name = p.name;   // 给玩家看的名字(车站名)
					output.presets.push(entry);
					// presetId→output.presets下标，给transit导出用(不可枚举，不会写进文件)
					if (!output.presetIndexById) Object.defineProperty(output, 'presetIndexById', { value: new Map(), enumerable: false });
					output.presetIndexById.set(p.id, output.presets.length - 1);
				});
			}
		}
	}

	ME.AREAS = AREAS;
	ME.DIRECTION_NAMES = DIRECTION_NAMES;
	ME.lotCorners = lotCorners;
	ME.lotAnchor = lotAnchor;
	ME.isLotRoadRef = isRoadRef;
	ME.sameLotRef = sameRef;
	ME.coverChain = coverChain;
	ME.remapLotAnchors = remapLotAnchors;
	ME.releaseLotAnchors = releaseLotAnchors;
	ME.lotRefsValid = lotRefsValid;
	ME.lotZ = lotZ;
	ME.orderCorners = orderCorners;
	ME.addLot = addLot;
	ME.describeLot = describeLot;
	ME.boundaryChainFor = boundaryChainFor;
	ME.boundaryRoadFor = boundaryRoadFor;
	ME.insetCorners = insetCorners;
	ME.nonBuildableCount = nonBuildableCount;
	ME.lotBaseRoadCheck = lotBaseRoadCheck;
	ME.lotFootprint = lotFootprint;
	ME.lotLockMask = lotLockMask;
	ME.flattenLotTerrain = flattenLotTerrain;
	ME.exportLots = exportLots;
	ME.PRESET = { PATH_HALF, MIN_LOT_EXTENT, MIN_GAP };
	ME.lotFrame = lotFrame;
	ME.localToWorld = localToWorld;
	ME.worldToLocal = worldToLocal;
	ME.requestPlacement = requestPlacement;
	ME.placePresetRect = placePresetRect;
	ME.replayPresets = replayPresets;
	ME.snapValue = snapValue;
	ME.snapDepth = snapDepth;
	ME.edgeSpan = edgeSpan;
	ME.rectFromEdge = rectFromEdge;
	ME.poolIndexAt = poolIndexAt;
	ME.nearestRoadEdge = nearestRoadEdge;
	ME.addPreset = addPreset;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
