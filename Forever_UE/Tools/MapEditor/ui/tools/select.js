// 选择模式(默认模式)：不用按Alt，鼠标悬停高亮将被选中的元素，单击选中并直接跳到它所属的模式。
// 可选：道路节点、道路、地块、预设、绿化区、线路节点、线路连线、公交线、公交站；被线路环当车站用的预设 → 跳到线路环并选中该站。
// 重叠时：点(节点/车站) > 线 > 面；同是线取高度更高的。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, D = UI.D;
	const BUS_STOP_PX = 10, BUS_LINE_PX = 4;

	function distToPts(w, pts) {
		let d = Infinity;
		for (let i = 0; i + 1 < pts.length; i++) d = Math.min(d, ME.segDistance(pts[i], pts[i + 1], w[0], w[1]));
		return d;
	}
	// 鼠标下最该选中的元素(同 S.sel 的形状)，没有返回null。
	UI.pickAny = function (w) {
		const m = S.model, r = UI.pickR(), tv = ME.transitView(m);
		// 1) 公交站
		for (const line of m.transit.roadLines || []) for (const s of line.stops) {
			const p = ME.busStopPoint(m, s);
			if (p && Math.hypot(p.x - w[0], p.y - w[1]) * S.view.scale <= BUS_STOP_PX) return { kind: 'bstop', id: s.id };
		}
		// 2) 节点(路网/线路取更近的；一样近取更高的)
		const n = ME.pickNode(m, w[0], w[1], r), tn = ME.pickNode(tv, w[0], w[1], r);
		if (n || tn) {
			if (n && tn) {
				const dn = Math.hypot(n.x - w[0], n.y - w[1]), dt = Math.hypot(tn.x - w[0], tn.y - w[1]);
				return (Math.abs(dn - dt) < 1e-9 ? (tn.z || 0) > (n.z || 0) : dt < dn) ? { kind: 'tnode', id: tn.id } : { kind: 'node', id: n.id };
			}
			return n ? { kind: 'node', id: n.id } : { kind: 'tnode', id: tn.id };
		}
		// 3) 线：正好点在公交线的彩色线上=公交线；否则路(整个路面都算)/线路连线，取更高的
		for (const line of m.transit.roadLines || []) {
			for (const hop of D.busLineHops(line)) if (hop && distToPts(w, hop.pts) * S.view.scale <= BUS_LINE_PX) return { kind: 'bline', id: line.id };
		}
		const ctx = UI.ctxHeight();
		let best = null;
		const consider = (net, list, kind, halfOf) => {
			for (const seg of list) {
				const g = ME.roadGeom(net, seg); if (!g) continue;
				const reach = Math.max(UI.pickR(5), halfOf(seg));   // 线：整个路面都算，画得很细时至少5像素
				if (w[0] < g.x0 - reach || w[0] > g.x1 + reach || w[1] < g.y0 - reach || w[1] > g.y1 + reach) continue;
				const hit = ME.nearestOnRoad(net, seg, w[0], w[1]);
				if (hit.dist > reach) continue;
				const z = ME.zAt(net, seg, ctx, hit.t);
				if (!best || z > best.z + 1e-6 || (Math.abs(z - best.z) <= 1e-6 && hit.dist < best.dist)) best = { kind, id: seg.id, z, dist: hit.dist };
			}
		};
		consider(m, m.roads, 'road', (seg) => ME.roadWidth(seg) / 2);
		consider(tv, tv.roads, 'tconn', () => UI.view.TRANSIT_WIDTH / 2);
		if (best) return { kind: best.kind, id: best.id };
		// 4) 面：预设(被线路环当车站用的跳到环) > 地块 > 绿化
		const uses = D.stationUses();
		for (const p of D.presets().values()) {
			if (!ME.pointInRing(w[0], w[1], p.poly)) continue;
			const u = uses.get(p.id);
			return u ? { kind: 'tloop', id: u[0].loop.id, index: u[0].index } : { kind: 'preset', id: p.id, lotId: p.lotId };
		}
		// 地块按扣掉缩进后的矩形(画出来的那一块)判定：手动缩进留出来的那一条不算地块(可能是绿化区)。
		for (const li of D.lots()) if (ME.pointInRing(w[0], w[1], li.inner || li.info.corners)) return { kind: 'lot', id: li.lot.id };
		const edge = ME.pickGreenEdge(m, w[0], w[1], r), gr = edge ? edge.green : ME.pickGreen(m, w[0], w[1]);
		return gr ? { kind: 'green', id: gr.id } : null;
	};

	UI.tools.select = {
		move(w) {
			const hit = UI.pickAny(w);
			if (JSON.stringify(hit) !== JSON.stringify(S.hover)) { S.hover = hit; UI.redraw(); }
		},
		down(w) { S.hover = null; UI.select(UI.pickAny(w), true); },
		cancel() { S.hover = null; },
		left(box) {
			box.append(UI.tips('select', [
				'鼠标移到元素上会高亮，点一下 = 选中它并切到它所属的模式(路网/地块/绿化/线路)。',
				'能选：道路节点、道路、地块和预设、绿化区、线路节点和连线、公交线和公交站；被线路环用作车站的预设会跳到线路环。',
				'重叠时节点和车站优先，其次是线(上面的优先)，最后是地块和绿化区。',
				'其他模式里选择要按住 Alt 再点(按住时同样会高亮将被选中的元素)，而且只选本模式的元素，免得和新建混在一起。',
				'右键或中键拖动 = 平移，滚轮 = 缩放，数字键 1~6 切换模式。',
			]));
		},
		right(box) {
			const m = S.model, t = m.transit;
			box.append(UI.h('地图概况'));
			const line = (name, n) => UI.row(name, UI.el('span', null, String(n)));
			box.append(line('道路', m.roads.length), line('节点', m.nodes.length), line('地块', m.lots.length), line('绿化区', m.greens.length),
				line('线路连线', t.conns.length), line('线路环', t.loops.length), line('公交线', (t.roadLines || []).length));
		},
	};
})();
