// 线路模式，三个子模式：
//   line 独立线路：火车铁轨/飞机航线的实体几何(节点+连线，每条连线有 route id)。交互和路网完全一样(共用 net.js)。
//   loop 独立路线环：把 预设建筑(车站) / 线路节点 依次连成环；环有名字、计划车辆数，车站可设停靠、可起名。
//   bus  路网路线：公交，站贴在路的某一侧，一串站首尾相接成一条环线。站可以直接拖、右键删、点线路中间加站。
// 右栏固定是"列表 → 线路 → 站点"三级；点任何一项 = 地图上选中并定位。数据/规则见 core/transit.js、core/busline.js。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, D = UI.D, V = UI.view;
	const BUS_STOP_PX = 10, BUS_LINE_PX = 5;
	const model = () => S.model;
	const noBubble = (node) => { node.addEventListener('click', (e) => e.stopPropagation()); node.addEventListener('mousedown', (e) => e.stopPropagation()); return node; };

	// ======================= 独立线路(共用 net.js) =======================
	const LO = { shape: 'line', type: 'ground', routeId: '', z: 0, zTerrain: false, snapNode: true, snapSeg: true, snapEdge: true, snapLot: true, snapAngle: true };
	const TYPE_HINTS = {
		ground: '平地：轨面取节点高度(扁S)，只拆迁，不改地形', hug: '路面贴合地形：高度跟着地形走，并请求地形贴合',
		fit: '地形贴合路面：轨面取节点高度(扁S)，整段把地形削平/填平到轨面', mouth: '隧道口：开洞+拆迁',
		tunnel: '隧道：高度取节点，不改地形/不拆迁', bridge: '桥：高度取节点，沿线放桥墩+拆迁',
	};
	const tNodeOf = (id) => ME.tNodeOf(model(), id), tConnOf = (id) => ME.tConnOf(model(), id);
	function refRouteId(ref) {
		if (ref.node !== undefined) return [...ME.tNodeRouteIds(model(), ref.node)][0] || '';
		if (ref.conn !== undefined) { const c = tConnOf(ref.conn); return c ? c.routeId : ''; }
		return '';
	}
	const line = UI.makeNetTool({
		kinds: { node: 'tnode', nodes: 'tnodes', seg: 'tconn' }, segKey: 'conn', opts: LO, names: { node: '线路节点', seg: '线路连线' },
		net: () => ME.transitView(model()), netOf: (m) => ME.transitView(m), nodeOf: tNodeOf, segOf: tConnOf,
		add(m, spec, ctx) { const r = ME.addTConn(m, Object.assign(spec, { type: LO.type, routeId: LO.routeId }), ctx); return r.error ? r : { seg: r.conn, endNodeId: r.conn.b }; },
		split: (m, id, t, ctx) => ME.splitTConnAt(m, id, t, ctx),
		moveNode: (m, id, x, y) => ME.moveTNode(m, id, x, y),
		zAt: (seg, t) => ME.tZProfile(model(), seg, UI.ctxHeight())(t),
		// route id 规则：面板填了id只能接同id的线；没填则继承起点/终点的id，两端id不同不能连。
		refProblem: (a, ref) => ME.resolveRouteId(model(), LO.routeId, a, ref).error || null,
		pendingColor: (p) => ME.routeColor(LO.routeId || refRouteId(p.a.ref)),
	});
	function routeIds() {
		const ids = new Set(['route_train', 'route_air']);
		for (const c of model().transit.conns) if (c.routeId) ids.add(c.routeId);
		return [...ids];
	}
	const routeIdList = () => UI.el('datalist', { id: 'routeIdList' }, ...routeIds().map((v) => UI.el('option', { value: v })));

	// ======================= 线路环 =======================
	const loop = { draft: [], lastAdd: 0 };   // draft=[{kind:'preset'|'node', ref}]
	// 鼠标下"可连的东西"：线路节点(优先) 或 预设矩形。only 给定时只在这些项里找。
	function loopHit(w, only) {
		const r = UI.pickR(), allowed = (kind, ref) => !only || only.some((it) => it.kind === kind && it.ref === ref);
		let best = null, bd = r;
		for (const n of model().transit.nodes) {
			if (!allowed('node', n.id)) continue;
			const d = Math.hypot(n.x - w[0], n.y - w[1]);
			if (d <= bd) { bd = d; best = { kind: 'node', ref: n.id, pos: [n.x, n.y] }; }
		}
		if (best) return best;
		for (const p of D.presets().values()) if (allowed('preset', p.id) && ME.pointInRing(w[0], w[1], p.poly)) return { kind: 'preset', ref: p.id, pos: [p.cx, p.cy], poly: p.poly };
		return null;
	}
	const selLoop = () => (S.sel && S.sel.kind === 'tloop' ? ME.tLoopOf(model(), S.sel.id) : null);
	function loopClick(w) {
		const cur = selLoop();
		if (cur) {
			// 选中了一个环：只认环上的项；点中=选中这一项(同一个点出现多次时连点轮换每一次经过)，点别处=取消选择。
			const hit = loopHit(w, cur.items);
			if (!hit) { UI.select(null); return; }
			const occ = [];
			cur.items.forEach((it, i) => { if (V.sameItem(it, hit)) occ.push(i); });
			const k = occ.indexOf(S.sel.index);
			UI.select({ kind: 'tloop', id: cur.id, index: k >= 0 ? occ[(k + 1) % occ.length] : occ[0] });
			return;
		}
		const hit = loopHit(w, null);
		if (!hit) { UI.say('点预设建筑(车站)或线路节点来连环'); return; }
		const items = loop.draft;
		if (items.length && V.sameItem(items[items.length - 1], hit)) { if (Date.now() - loop.lastAdd > 500) UI.say('和上一个点相同(双击或 Enter 完成环)'); return; }
		loop.lastAdd = Date.now();
		const trial = ME.loopRouteId(model(), items.concat([{ kind: hit.kind, ref: hit.ref }]), LO.routeId);
		if (trial.error && !/没有线路id/.test(trial.error)) { UI.say(trial.error); return; }
		items.push({ kind: hit.kind, ref: hit.ref });
		UI.refreshPanels(true);
	}
	function loopFinish() {
		const items = loop.draft;
		if (items.length < 2) { UI.say('环至少要2个点'); return; }
		if (items.length > 2 && V.sameItem(items[0], items[items.length - 1])) items.pop();   // 点回了起点：末项就是闭合
		const res = UI.modelOp((m) => ME.addTLoop(m, items, LO.routeId));
		if (res.loop) { loop.draft = []; UI.select({ kind: 'tloop', id: res.loop.id, index: null }); UI.say(`已建线路环${res.loop.id}：每个车站默认不停靠，在右边勾选要停的站`); }
	}
	// 鼠标下的环(线上/项上)，没有返回null。
	function loopAt(w) {
		const m = model(), r = Math.max(UI.pickR(), 0.6), pres = D.presets();
		let best = null, bd = r;
		for (const l of m.transit.loops) {
			let d = Infinity;
			for (const seg of ME.loopSegments(m, l, pres)) for (let i = 0; i + 1 < seg.pts.length; i++) d = Math.min(d, ME.segDistance(seg.pts[i], seg.pts[i + 1], w[0], w[1]));
			for (const it of l.items) {
				if (it.kind === 'preset') { const p = pres.get(it.ref); if (p && ME.pointInRing(w[0], w[1], p.poly)) d = 0; }
				else { const n = tNodeOf(it.ref); if (n) d = Math.min(d, Math.hypot(n.x - w[0], n.y - w[1])); }
			}
			if (d <= bd) { bd = d; best = l; }
		}
		return best;
	}
	// Alt+点：选中点到的环；别处=取消选择。
	function loopPick(w) {
		const best = loopAt(w);
		loop.draft = [];
		UI.select(best ? { kind: 'tloop', id: best.id, index: null } : null);
	}
	function loopOverlay(g, m) {
		const md = model(), draft = loop.draft, cur = selLoop();
		if (draft.length) {
			const rid = ME.loopRouteId(md, draft, LO.routeId);
			const tmp = { routeId: rid.routeId || LO.routeId || '', items: draft.map((it) => (it.kind === 'preset' ? { kind: 'preset', ref: it.ref, stop: false } : { kind: 'node', ref: it.ref })) };
			V.drawLoop(g, tmp, { open: true });
		}
		if (!m) return;
		const hit = loopHit(m, cur ? cur.items : null);
		if (!cur && draft.length) {
			const last = draft[draft.length - 1], pres = D.presets();
			const lp = last.kind === 'node' ? tNodeOf(last.ref) : pres.get(last.ref);
			if (lp) { g.setLineDash([3, 5]); g.strokeStyle = '#fff'; g.lineWidth = 1.5; V.poly(g, [last.kind === 'node' ? [lp.x, lp.y] : [lp.cx, lp.cy], hit ? hit.pos : m]); g.stroke(); g.setLineDash([]); }
		}
		if (hit) {
			const col = '#4c9ffe';
			if (hit.poly) { V.poly(g, hit.poly, true); g.fillStyle = col + '33'; g.fill(); g.strokeStyle = col; g.lineWidth = 2.5; g.stroke(); }
			V.ring(g, hit.pos[0], hit.pos[1], 9, col, 2.5);
		}
	}

	// ======================= 公交 =======================
	const bus = { draft: [], newLine: false, station: ME.BUS_STATION_IDS[0] };   // newLine=点了"新建线路"：之后的点击都是给草稿加站
	const busLines = () => model().transit.roadLines || [];
	const stopPx = (stop, w) => { const p = ME.busStopPoint(model(), stop); return p ? Math.hypot(p.x - w[0], p.y - w[1]) * S.view.scale : Infinity; };
	function busStopAt(w) {
		for (const l of busLines()) for (const s of l.stops) if (stopPx(s, w) <= BUS_STOP_PX) return { line: l, stop: s };
		return null;
	}
	// 鼠标下的公交线(离它的行车路线不超过几个像素)：{line, hop}；多条重叠时优先当前选中的线。
	function busLineAt(w) {
		const cur = S.sel && (S.sel.kind === 'bline' ? S.sel.id : S.sel.kind === 'bstop' ? (ME.busStopOf(model(), S.sel.id) || { line: {} }).line.id : null);
		let best = null;
		for (const l of busLines()) {
			const hop = ME.busNearestHop(model(), l, w[0], w[1], D.busLineHops(l));
			if (!hop || hop.dist * S.view.scale > BUS_LINE_PX) continue;
			if (!best || l.id === cur || (best.line.id !== cur && hop.dist < best.hop.dist)) best = { line: l, hop };
			if (l.id === cur) break;
		}
		return best;
	}
	const drafting = () => bus.newLine || bus.draft.length > 0;
	function busDraftClick(w) {
		const draft = bus.draft;
		if (draft.length >= 2 && stopPx(draft[0], w) <= BUS_STOP_PX) { busFinish(); return; }   // 点回起始站 = 闭合
		const snap = ME.busSnap(model(), w[0], w[1], UI.pickR(8));
		if (!snap) { UI.say('点在路的某一侧来放公交站(不吸附节点/路口)'); return; }
		if (!snap.ok) { UI.say(snap.reason); return; }
		const stop = { road: snap.road, t: snap.t, side: snap.side, station: bus.station };
		if (draft.length) {
			const last = draft[draft.length - 1];
			if (stopPx(last, w) <= BUS_STOP_PX) return;   // 点在上一站上：忽略
			if (!D.busHop(last, stop)) { UI.say('从上一站开不到这里(单行道/不连通)，不能在这里建站'); return; }
		}
		draft.push(stop);
		UI.refreshPanels(true);
	}
	function busFinish() {
		if (bus.draft.length < 2) { UI.say('公交线至少要2个站'); return; }
		const res = UI.modelOp((m) => ME.addBusLine(m, bus.draft));
		if (res.line) { bus.draft = []; bus.newLine = false; UI.select({ kind: 'bline', id: res.line.id }); UI.say(`已建公交线${res.line.id}(${res.line.stops.length}站)`); }
	}
	function busDown(w, e) {
		if (e.altKey) {   // Alt：只选不改
			const hs = busStopAt(w), hl = hs ? null : busLineAt(w);
			bus.draft = []; bus.newLine = false;
			UI.select(hs ? { kind: 'bstop', id: hs.stop.id } : hl ? { kind: 'bline', id: hl.line.id } : null);
			return;
		}
		if (drafting()) { busDraftClick(w); return; }
		// 已有站：按住拖=沿路移动，单击=选中
		const hs = busStopAt(w);
		if (hs) {
			UI.select({ kind: 'bstop', id: hs.stop.id });
			const id = hs.stop.id;
			UI.startDrag(e, {
				type: 'bstop', threshold: 5, at: null, ok: false, id,
				move(p) {
					const snap = ME.busSnap(model(), p[0], p[1], UI.pickR(8));
					this.at = snap && snap.ok ? snap : null;
					const h = ME.busStopOf(model(), id);
					if (this.at && h) {
						const n = h.line.stops.length, prev = h.line.stops[(h.index + n - 1) % n], next = h.line.stops[(h.index + 1) % n];
						this.hops = [D.busHop(prev, this.at), D.busHop(this.at, next)];
						this.ok = !!(this.hops[0] && this.hops[1]);
					} else { this.hops = null; this.ok = false; }
				},
				up(p, ev, moved) {
					if (!moved) return;
					if (!this.at) { UI.say('要拖到路的某一侧'); return; }
					UI.modelOp((m) => ME.moveBusStop(m, id, this.at));
				},
			});
			return;
		}
		// 已有线路的路径上(不在站上)：在此处给这条线插入一个站
		const hl = busLineAt(w);
		if (hl) {
			const snap = ME.busSnap(model(), w[0], w[1], UI.pickR(8));
			if (!snap || !snap.ok) { UI.say(snap ? snap.reason : '点在路上'); return; }
			const res = UI.modelOp((m) => ME.insertBusStop(m, hl.line.id, hl.hop.index, snap, bus.station));
			if (res.stop) { UI.select({ kind: 'bstop', id: res.stop.id }); UI.say('已加站'); }
			return;
		}
		busDraftClick(w);   // 空路上直接点 = 开始一条新线
	}
	// 右键：草稿里退一站；否则点在已有站上 = 删除这个站。
	function busRight(w) {
		if (bus.draft.length) { bus.draft.pop(); UI.refreshPanels(true); return true; }
		if (bus.newLine) { bus.newLine = false; UI.refreshPanels(true); return true; }
		const hs = busStopAt(w);
		if (hs) { UI.modelOp((m) => { ME.deleteBusStop(m, hs.stop.id); }); if (S.sel && !UI.selExists(S.sel)) UI.select(null); UI.say(hs.line.stops.length < 2 ? '线上不足2站，整条线已删除' : '已删除这个站'); return true; }
		return false;
	}
	function busOverlay(g, m) {
		const md = model(), draft = bus.draft, d = S.drag;
		// 草稿：已点的站和它们之间的路线
		if (draft.length) {
			g.lineCap = 'round'; g.lineJoin = 'round';
			for (let i = 0; i + 1 < draft.length; i++) { const hop = D.busHop(draft[i], draft[i + 1]); if (hop) { V.poly(g, hop.pts); g.strokeStyle = '#ffffffcc'; g.lineWidth = 3.5; g.stroke(); } }
			draft.forEach((s, i) => V.drawBusStop(g, s, '#ffd24c', i + 1));
		}
		// 拖站预览：新位置 + 前后两段路线(绿=通，红=不通)
		if (d && d.type === 'bstop') {
			if (!d.moved || !d.at) return;
			const p = ME.busStopPoint(md, d.at);
			for (const hop of d.hops || []) if (hop) { V.poly(g, hop.pts); g.strokeStyle = '#4cff9e'; g.lineWidth = 3; g.stroke(); }
			if (p) V.ring(g, p.x, p.y, 9, d.ok ? '#4cff9e' : '#ff4d4d', 2.5);
			if (!d.ok && p) { const [sx, sy] = UI.toScreen(p.x, p.y); V.label(g, '放在这里前后开不通', sx + 14, sy - 12, '#ffb3b3', 'left', 12); }
			return;
		}
		if (!m) return;
		const [mx, my] = UI.toScreen(m[0], m[1]);
		if (!drafting()) {
			const hs = busStopAt(m);
			if (hs) { const p = ME.busStopPoint(md, hs.stop); V.ring(g, p.x, p.y, 10, '#4cff9e', 2); V.label(g, '拖动=移动  右键=删除', mx + 14, my - 12, '#b9ffd9', 'left', 12); return; }
			const hl = busLineAt(m), snap = hl ? ME.busSnap(md, m[0], m[1], UI.pickR(8)) : null;
			if (hl && snap && snap.ok) { const p = ME.busStopPoint(md, snap); V.ring(g, p.x, p.y, 8, '#4cff9e', 2); V.label(g, `点击 = 给${hl.line.name || '线' + hl.line.id}加站`, mx + 14, my - 12, '#b9ffd9', 'left', 12); return; }
		}
		// 新线草稿的鼠标预览：吸附的路侧落点；上一站→落点的行车路线(实线)，开不通则红色虚线直连。
		const last = draft.length ? draft[draft.length - 1] : null;
		const closing = draft.length >= 2 && stopPx(draft[0], m) <= BUS_STOP_PX;
		let target = null, good = true, tip = '';
		if (closing) { target = draft[0]; good = !!D.busHop(last, draft[0]); tip = good ? '点击闭合成环' : '最后一站开不回起始站'; }
		else {
			const snap = ME.busSnap(md, m[0], m[1], UI.pickR(8));
			if (snap) { target = snap; if (!snap.ok) { good = false; tip = snap.reason; } else if (last && !D.busHop(last, snap)) { good = false; tip = '从上一站开不到这里，不能建站'; } }
		}
		if (last) {
			const lp = ME.busStopPoint(md, last), tp = target ? ME.busStopPoint(md, target) : null, hop = target && good ? D.busHop(last, target) : null;
			if (hop) { V.poly(g, hop.pts); g.setLineDash([]); g.strokeStyle = '#4cff9e'; g.lineWidth = 3.5; g.lineCap = 'round'; g.lineJoin = 'round'; g.stroke(); V.label(g, (hop.length * 10).toFixed(0) + ' m', mx - 16, my + 4, '#9ff0b4', 'right', 13); }
			else if (lp) { V.poly(g, [[lp.x, lp.y], tp ? [tp.x, tp.y] : m]); g.setLineDash([7, 5]); g.strokeStyle = '#ff4d4d'; g.lineWidth = 2.5; g.stroke(); g.setLineDash([]); }
		}
		if (target) { const tp = ME.busStopPoint(md, target); if (tp) V.ring(g, tp.x, tp.y, 9, good ? '#4cff9e' : '#ff4d4d', 2); }
		if (tip) V.label(g, tip, mx + 14, my - 12, good ? '#9ff0b4' : '#ffb3b3', 'left', 12);
	}

	// ======================= 工具对象 =======================
	const tool = UI.tools.transit = { sub: 'line', line };
	tool.setSub = function (sub, keepSel) {
		if (tool.sub === sub && keepSel) return;
		tool.cancel();
		tool.sub = sub;
		if (!keepSel) S.sel = null;
		S.dirty.scene = S.dirty.over = true;
		UI.refreshPanels(true);
	};
	tool.stateKey = () => JSON.stringify([tool.sub, LO, loop.draft.length, bus.draft.length, bus.newLine, bus.station]);
	tool.cancel = function () { line.cancel(); loop.draft = []; bus.draft = []; bus.newLine = false; };
	tool.drawing = () => (tool.sub === 'line' ? line.drawing() : tool.sub === 'loop' ? loop.draft.length > 0 : bus.newLine || bus.draft.length > 0);
	tool.down = function (w, e) {
		if (tool.sub === 'line') line.down(w, e);
		else if (tool.sub === 'loop') { if (e.altKey) loopPick(w); else loopClick(w); }
		else busDown(w, e);
	};
	// 按住Alt点这里会选中什么(悬停高亮用)。
	tool.altPick = function (w) {
		if (tool.sub === 'line') return line.altPick(w);
		if (tool.sub === 'loop') { const l = loopAt(w); return l ? { kind: 'tloop', id: l.id, index: null } : null; }
		const hs = busStopAt(w), hl = hs ? null : busLineAt(w);
		return hs ? { kind: 'bstop', id: hs.stop.id } : hl ? { kind: 'bline', id: hl.line.id } : null;
	};
	tool.dbl = function () { if (tool.sub === 'loop' && loop.draft.length >= 2 && !selLoop()) loopFinish(); };
	tool.rightClick = function (w) {
		if (tool.sub === 'line') return line.rightClick();
		if (tool.sub === 'loop') { if (loop.draft.length) { loop.draft.pop(); UI.refreshPanels(true); return true; } return false; }
		return busRight(w);
	};
	tool.key = function (e) {
		if (tool.sub === 'line') return line.key(e);
		const draft = tool.sub === 'loop' ? loop.draft : bus.draft;
		if (e.key === 'Enter' && draft.length) { if (tool.sub === 'loop') loopFinish(); else busFinish(); return true; }
		if (e.key === 'Backspace' && draft.length) { draft.pop(); UI.refreshPanels(true); return true; }
		return false;
	};
	tool.wheel = (e) => (tool.sub === 'line' ? line.wheel(e) : false);
	tool.overlay = function (g, m) {
		if (tool.sub === 'line') line.overlay(g, m);
		else if (tool.sub === 'loop') loopOverlay(g, m);
		else busOverlay(g, m);
	};

	// ======================= 左栏 =======================
	tool.left = function (box) {
		const again = () => UI.refreshPanels(true);
		box.append(UI.tabs(UI.btn('独立线路', () => tool.setSub('line'), tool.sub === 'line'), UI.btn('独立路线环', () => tool.setSub('loop'), tool.sub === 'loop'), UI.btn('路网路线', () => tool.setSub('bus'), tool.sub === 'bus')));
		if (tool.sub === 'line') {
			box.append(UI.tips('tline', [
				'火车铁轨/飞机航线的实体几何。画法、吸附、选择、拖动都和路网一样：点击=起点→(控制点)→终点，连续画，右键/Esc 结束，T 切直线/曲线，Alt+滚轮调高度，双击线路中间=加节点。',
				'route id = 线路所属 route mod 的 id(如 route_train / route_air)，每个 id 一个颜色。填了：只能从同 id 的线接出；没填：从有 id 的线接出会继承它的 id。',
				'实体线路不连车站：站到线路的缺口由游戏里的 route mod(--skip)补。线路之间同层交叉不会自动建节点，只出警告。',
			]));
			box.append(UI.row('route id', UI.text(LO.routeId, (v) => { LO.routeId = v; again(); UI.redraw(); }, { list: 'routeIdList', placeholder: '空=自动(继承起点)' }), routeIdList()));
			if (LO.routeId) box.append(UI.el('div', { class: 'hint', style: 'color:' + ME.routeColor(LO.routeId) }, '■ ' + LO.routeId));
			box.append(UI.h('画法'), line.shapeTabs());
			box.append(UI.row('类型', UI.sel(ME.TRANSIT_TYPES.map((k) => [k, ME.TRANSIT_TYPE_NAMES[k]]), LO.type, (v) => { LO.type = v; again(); })));
			box.append(UI.hint(TYPE_HINTS[LO.type]), line.heightRow());
			box.append(UI.h('吸附'), line.snapChecks([['snapNode', '节点', '点到已有节点上'], ['snapSeg', '线路', '线路中间(自动切开；隧道/隧道口/桥不能切)'], ['snapEdge', '边界', '地图边界(建城外连接点)'],
				['snapLot', '地块角点', '新建/移动节点时'], ['snapAngle', '角度', '新建：直角/平角；拖动节点/把手：让两侧相切']]));
		} else if (tool.sub === 'loop') {
			box.append(UI.tips('tloop', [
				'新建环：依次点 预设建筑(车站) / 线路节点，同一个点可以加多次(比如车站往返各停一次)；Enter / 双击 / 下面的按钮完成(首尾自动相连)；右键/Backspace 退一个点；Esc 取消。',
				'相邻两点若能经同 id 的实体线路连通就沿线路画实线，否则画虚线(游戏里由 route mod 补)。',
				'新环的车站默认都不停靠：在右边的列表里选中环，勾选要停的站，还可以给环和车站起名、填计划车辆数。',
				'按住 Alt 点 = 选环；选中环后点环上的车站/节点 = 选中这一项。',
			]));
			box.append(UI.row('route id', UI.text(LO.routeId, (v) => { LO.routeId = v; again(); }, { list: 'routeIdList', placeholder: '空=取经过的线路的id' }), routeIdList()));
			box.append(UI.hint(`正在连：${loop.draft.length} 个点`));
			box.append(UI.tabs(UI.btn('完成环', loopFinish, false, { disabled: loop.draft.length < 2 }), UI.btn('退一个点', () => { loop.draft.pop(); again(); UI.redraw(); }, false, { disabled: !loop.draft.length })));
		} else {
			box.append(UI.tips('tbus', [
				'新建线路：点右边的"＋新建线路"，或直接点一条没有公交线经过的路；在路的某一侧点一下 = 放一个站(不吸附路口)，依次点下一站，点回起始站 / Enter 完成。右键退一站，Esc 取消。',
				'已有线路：站上按住拖 = 沿路移动；站上右键 = 删除；点线路上不是站的地方 = 在此处加站。',
				'鼠标处会画出从上一站开到这里的路线；开不通(单行道/路不连通)时不能建站。单行道没有车道的一侧不能放站。',
				'按住 Alt 点 = 只选中站/线。游戏里 config 写 "route_bus --skip" 才读这些线。',
			]));
			box.append(UI.row('站点资产', UI.sel(ME.BUS_STATION_IDS.map((v) => [v, v]), bus.station, (v) => { bus.station = v; })));
			if (drafting()) {
				box.append(UI.hint(`正在建新线：${bus.draft.length} 站`));
				box.append(UI.tabs(UI.btn('完成(回到起点)', busFinish, false, { disabled: bus.draft.length < 2 }), UI.btn('取消', () => { bus.draft = []; bus.newLine = false; again(); UI.redraw(); })));
			}
		}
	};

	// ======================= 右栏：列表 → 线路 → 站点 =======================
	const dim = (text) => UI.el('span', { class: 'dim' }, text);
	const grow = (text) => UI.el('span', { class: 'grow' }, text);
	const nameInput = (value, placeholder, onchange) => noBubble(UI.text(value || '', onchange, { placeholder }));

	function rightLine(box) {
		const m = model(), sel = S.sel, conns = m.transit.conns;
		// 列表：按 route id 分组
		const groups = new Map();
		for (const c of conns) { const k = c.routeId || ''; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(c); }
		box.append(UI.h(`线路(${groups.size} 个 route id，${conns.length} 条连线)`));
		if (!groups.size) box.append(UI.hint('还没有线路。在左边选好 route id 和类型，在地图上画。'));
		const curId = sel && sel.kind === 'tconn' && tConnOf(sel.id) ? (tConnOf(sel.id).routeId || '') : null;
		for (const [rid, list] of groups) {
			const total = list.reduce((s, c) => s + ME.tConnLength(m, c), 0);
			box.append(UI.item([UI.swatch(ME.routeColor(rid)), grow(rid || '(没填 route id)'), dim(`${list.length}条 ${(total * 10).toFixed(0)}m`)],
				() => { UI.select({ kind: 'tconn', id: list[0].id }); UI.focus(list.map((c) => ({ kind: 'tconn', id: c.id }))); }, curId === rid));
			if (curId === rid) {
				// 整组改id：这个id下所有连线一起改
				box.append(UI.el('div', { class: 'sub' }, UI.row('route id', nameInput(rid, '必填', (v) => UI.modelOp((mm) => {
					for (let guard = 0; guard < 4096; guard++) {
						const c = mm.transit.conns.find((q) => (q.routeId || '') === rid && (q.routeId || '') !== v);
						if (!c) break;
						const r = ME.setTRouteId(mm, c.id, v);
						if (r.error) return r;
					}
				})), UI.hint('改这里 = 这个 id 下的全部连线一起改'))));
			}
		}
		box.append(UI.h('选中'));
		if (!sel || !UI.selExists(sel)) { box.append(UI.hint('无。按住 Alt 点线路节点或连线。')); return; }
		if (sel.kind === 'tnodes') box.append(UI.el('div', null, `框选了 ${sel.ids.filter((id) => tNodeOf(id)).length} 个线路节点`), UI.btn('删除选中节点', UI.deleteSelection));
		else if (sel.kind === 'tnode') {
			const n = tNodeOf(sel.id), ids = [...ME.tNodeRouteIds(m, n.id)];
			box.append(UI.el('div', null, `线路节点 ${n.id}${n.extern ? '(城外连接点)' : ''}  连着 ${ME.tNodeDegree(m, n.id)} 条线  ${ids.join(',') || '(无 route id)'}`));
			box.append(...line.xyRows(n), line.nodeHeightRow(n), UI.btn('删除节点及其线路', UI.deleteSelection));
		} else if (sel.kind === 'tconn') {
			const c = tConnOf(sel.id);
			box.append(UI.el('div', null, `线路连线 ${c.id}  长 ${(ME.tConnLength(m, c) * 10).toFixed(0)}m`));
			box.append(UI.row('route id', UI.text(c.routeId, (v) => UI.modelOp((mm) => ME.setTRouteId(mm, c.id, v)), { list: 'routeIdList', placeholder: '必填' }), routeIdList()));
			box.append(UI.hint('在这里改 id 只改相连的同一串线。'));
			box.append(UI.row('类型', UI.sel(ME.TRANSIT_TYPES.map((k) => [k, ME.TRANSIT_TYPE_NAMES[k]]), c.type, (v) => UI.modelOp(() => { tConnOf(c.id).type = v; }))));
			box.append(line.nodeHeightRow(tNodeOf(c.a), '起点高度'), line.nodeHeightRow(tNodeOf(c.b), '终点高度'));
			box.append(UI.tabs(UI.btn('拉直', () => UI.modelOp(() => { tConnOf(c.id).ctrl = null; }), false, { disabled: !c.ctrl }), UI.btn('删除连线', UI.deleteSelection)));
		}
	}

	function rightLoop(box) {
		const m = model(), loops = m.transit.loops, pres = D.presets(), sel = S.sel;
		box.append(UI.h(`线路环(${loops.length})`));
		if (!loops.length) box.append(UI.hint('还没有线路环。在地图上依次点车站(预设建筑)和线路节点来连。'));
		for (const l of loops) {
			const on = sel && sel.kind === 'tloop' && sel.id === l.id;
			const stations = l.items.map((it, i) => ({ it, i })).filter((x) => x.it.kind === 'preset'), passes = l.items.length - stations.length;
			box.append(UI.item([UI.swatch(ME.routeColor(l.routeId)), grow(l.name || ('环' + l.id)), dim(`${l.routeId}  ${stations.length}站 停${stations.filter((x) => x.it.stop).length}`)],
				() => UI.jumpTo([{ kind: 'tloop', id: l.id, index: null }]), on));
			if (!on) continue;
			const edit = (fn) => UI.modelOp(() => { fn(ME.tLoopOf(model(), l.id)); });
			const sub = UI.el('div', { class: 'sub' });
			sub.append(UI.row('名称', nameInput(l.name, '给玩家看的线路名，可空', (v) => edit((q) => { if (v) q.name = v; else delete q.name; }))));
			sub.append(UI.row('route id', UI.el('span', null, l.routeId)));
			// 计划车辆数：0=这条线不投放载具；留空或负数=用游戏里该线路mod的默认值。
			sub.append(UI.row('计划车辆', noBubble(UI.num(Number.isInteger(l.vehicles) && l.vehicles >= 0 ? l.vehicles : '', (v) => edit((q) => { if (isNaN(v) || v < 0) delete q.vehicles; else q.vehicles = Math.round(v); }), { min: 0, step: 1, placeholder: '默认' })), UI.hint('0=不投放 空=默认')));
			sub.append(UI.h('车站'));
			if (!stations.length) sub.append(UI.hint('这个环没有经过任何车站(预设建筑)。'));
			for (const { it, i } of stations) {
				const p = UI.findPreset(it.ref), placed = pres.get(it.ref);
				// 同一个站在环里出现多次时标出是第几次经过
				const times = l.items.map((o, k) => (V.sameItem(o, it) ? k : -1)).filter((k) => k >= 0);
				sub.append(UI.item([
					dim(String(i + 1)),
					p ? nameInput(p.preset.name, (p.preset.modId || '车站') + ' 的站名', (v) => UI.modelOp(() => { const q = UI.findPreset(it.ref).preset; if (v) q.name = v; else delete q.name; })) : grow('(预设已删除)'),
					times.length > 1 ? dim(`第${times.indexOf(i) + 1}/${times.length}次`) : null,
					placed ? null : UI.el('span', { class: 'bad', title: '预设没放置成功' }, '⚠'),
					noBubble(UI.check('停靠', !!it.stop, (v) => UI.modelOp((mm) => { ME.setLoopStop(mm, l.id, i, v); }), { title: '勾上=列车/飞机在这个站停靠' })),
				], () => UI.jumpTo([{ kind: 'tloop', id: l.id, index: i }]), sel.index === i));
			}
			if (passes) sub.append(UI.hint(`另外经过 ${passes} 个线路节点(只经过，不停)。`));
			if (!l.items.some((it) => it.stop)) sub.append(UI.el('div', { class: 'warn' }, '还没有设置停靠的站，游戏里这条环会被丢弃'));
			sub.append(UI.btn('删除线路环', UI.deleteSelection));
			box.append(sub);
		}
	}

	function rightBus(box) {
		const m = model(), lines = busLines(), sel = S.sel;
		const selStop = sel && sel.kind === 'bstop' ? ME.busStopOf(m, sel.id) : null;
		const curLine = sel && sel.kind === 'bline' ? sel.id : selStop ? selStop.line.id : null;
		box.append(UI.h(`公交线(${lines.length})`, UI.btn('＋新建线路', () => { bus.draft = []; bus.newLine = true; UI.select(null); UI.refreshPanels(true); UI.say('在路的某一侧依次点站，点回起始站完成'); }, bus.newLine)));
		if (!lines.length) box.append(UI.hint('还没有公交线。'));
		for (const l of lines) {
			const hops = D.busLineHops(l), total = hops.reduce((s, h) => s + (h ? h.length : 0), 0), broken = hops.some((h) => !h), on = curLine === l.id;
			box.append(UI.item([UI.swatch(V.busColor(l.id)), grow(l.name || ('线' + l.id)), broken ? UI.el('span', { class: 'bad', title: '有一段开不通' }, '⚠') : null, dim(`${l.stops.length}站 ${(total * 10).toFixed(0)}m`)],
				() => UI.jumpTo([{ kind: 'bline', id: l.id }]), on && !selStop));
			if (!on) continue;
			const sub = UI.el('div', { class: 'sub' });
			sub.append(UI.row('名称', nameInput(l.name, '给玩家看的线路名，可空', (v) => UI.modelOp(() => { const q = ME.busLineOf(model(), l.id); if (v) q.name = v; else delete q.name; }))));
			if (broken) sub.append(UI.el('div', { class: 'warn' }, '有一段开不通(路网被改过)，游戏里这条线会被丢弃'));
			sub.append(UI.h('站点'));
			l.stops.forEach((s, i) => {
				const road = ME.roadOf(m, s.road), picked = selStop && selStop.stop.id === s.id;
				sub.append(UI.item([
					dim(String(i + 1)),
					nameInput(s.name, '站名(空=自动)', (v) => UI.modelOp(() => { const q = ME.busStopOf(model(), s.id).stop; if (v) q.name = v; else delete q.name; })),
					hops[i] ? null : UI.el('span', { class: 'bad', title: '到下一站开不通' }, '⚠'),
					dim(road ? (road.name || ('路' + road.id)) : '(路已不存在)'),
					noBubble(UI.btn('删', () => { UI.modelOp((mm) => { ME.deleteBusStop(mm, s.id); }); if (S.sel && !UI.selExists(S.sel)) UI.select(null); }, false, { title: '删除这个站(线不足2站整条删)' })),
				], () => UI.jumpTo([{ kind: 'bstop', id: s.id }]), picked));
				if (picked) {
					const options = [...new Set(ME.BUS_STATION_IDS.concat(s.station ? [s.station] : []))].map((v) => [v, v]);
					sub.append(UI.el('div', { class: 'sub' },
						UI.row('站点资产', UI.sel(options, s.station, (v) => UI.modelOp((mm) => { ME.setBusStopStation(mm, s.id, v); }))),
						UI.row('所在侧', UI.el('span', null, s.side === 0 ? '路的右手侧(行车 起点→终点)' : '路的左手侧(行车 终点→起点)'))));
				}
			});
			sub.append(UI.btn('删除公交线', () => { UI.select({ kind: 'bline', id: l.id }); UI.deleteSelection(); }));
			box.append(sub);
		}
	}
	tool.right = function (box) {
		if (tool.sub === 'line') rightLine(box);
		else if (tool.sub === 'loop') rightLoop(box);
		else rightBus(box);
	};
})();
