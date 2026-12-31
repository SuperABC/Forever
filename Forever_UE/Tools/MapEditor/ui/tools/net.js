// 路网工具和"线路·独立线路"共用的交互：画线(直线/曲线、连续画、各种吸附)、Alt选择、拖节点、拖曲线把手、框选、双击切开。
// 两者只差数据放在哪(model.nodes/roads 还是 model.transit.nodes/conns)和少量规则，差别都由 cfg 提供：
//   cfg = { kinds:{node,nodes,seg}, segKey:'road'|'conn', opts(面板参数对象), net(), nodeOf(id), segOf(id),
//           add(model, spec, ctx) → {seg, endNodeId}|{error}, split(model, segId, t, ctx) → node|null, moveNode(model, id, x, y),
//           zAt(seg, t), refProblem(pendingRef, ref) → 原因|null, pendingColor(), names:{node,seg} }
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, V = UI.view;
	const DRAG_TOL_PX = 14;   // 拖节点/把手时，鼠标离候选吸附线这么近(屏幕像素)才吸

	UI.makeNetTool = function (cfg) {
		const O = cfg.opts, K = cfg.kinds;
		const tool = { pending: null };
		let dblPendingBefore = false;
		const model = () => S.model;
		const U = () => ({ net: cfg.net(), model: model(), segKey: cfg.segKey, opts: O, pending: tool.pending, r: UI.pickR() });
		const isNodeRef = (ref) => ref.node !== undefined, isSegRef = (ref) => ref[cfg.segKey] !== undefined;

		// 落点sp上的节点高度：已有节点沿用自己的；线中间(T口)取线在该处的高度；新点用面板的高度(或地形高度)。
		function previewZ(sp) {
			if (isNodeRef(sp.ref)) { const n = cfg.nodeOf(sp.ref.node); return n ? (n.z || 0) : 0; }
			if (isSegRef(sp.ref)) { const seg = cfg.segOf(sp.ref[cfg.segKey]); return seg ? cfg.zAt(seg, sp.ref.t) : 0; }
			return O.zTerrain ? S.terrain.sampleHeight(sp.point[0], sp.point[1]) : O.z;
		}
		const problem = (ref) => (cfg.refProblem ? cfg.refProblem(tool.pending ? tool.pending.a.ref : ref, ref) : null);
		const handleOf = (seg) => { const g = ME.roadGeom(cfg.net(), seg); return g ? (g.q.c || [(g.q.p0[0] + g.q.p1[0]) / 2, (g.q.p0[1] + g.q.p1[1]) / 2]) : null; };

		// ---- 画线 ----
		function click(w) {
			const sp = ME.snapPoint(U(), w);
			if (tool.pending && isNodeRef(sp.ref) && tool.pending.a.ref.node === sp.ref.node) return;   // 点在起点上/双击的第二下：忽略
			const err = problem(sp.ref);
			if (err) { UI.say(err); return; }
			const z = previewZ(sp);
			if (!tool.pending) {
				tool.pending = { a: { x: sp.point[0], y: sp.point[1], ref: Object.assign({}, sp.ref), z } };
				if (!isNodeRef(sp.ref) && !isSegRef(sp.ref)) tool.pending.a.ref.z = z;
				return;
			}
			const p = tool.pending;
			if (O.shape === 'curve' && !p.ctrl) { const ra = ME.ctrlSnap(U(), w); p.ctrl = ra ? ra.point : [w[0], w[1]]; return; }
			const refB = Object.assign({}, sp.ref);
			if (!isNodeRef(refB) && !isSegRef(refB)) refB.z = z;
			tool.pending = null;
			const res = UI.modelOp((m) => cfg.add(m, { a: p.a.ref, b: refB, ctrl: p.ctrl || null }, UI.ctxHeight()));
			if (res.seg) {
				S.sel = { kind: K.seg, id: res.seg.id };
				// 连续画：以刚建好的终点为起点继续下一条(终点是城外连接点则结束)。右键/Esc结束。
				const end = cfg.nodeOf(res.endNodeId);
				if (end && !end.extern) tool.pending = { a: { x: end.x, y: end.y, ref: { node: end.id }, z: end.z || 0 } };
			}
		}
		// 双击线上一点：在此处加一个节点把线切开(隧道/桥不能从中间切)。
		// 双击的第一下已经按"单击"处理过了：原来没在画 → 第一下只是设了起点，取消它；原来在画 → 第一下已经把线连到这里了。
		function dblSplit(w) {
			if (!dblPendingBefore) tool.pending = null;
			const net = cfg.net(), r = UI.pickR();
			const hit = ME.pickRoad(net, w[0], w[1], r);
			if (!hit) return;
			if (ME.pickNode(net, w[0], w[1], r)) { UI.say('这里已经有节点了'); return; }
			if (!ME.canSplit(hit.road)) { UI.say('隧道/桥不能从中间切开'); return; }
			let nodeId = null;
			const res = UI.modelOp((m) => { const n = cfg.split(m, hit.road.id, hit.t, UI.ctxHeight()); if (!n) return { error: '这里不能切开' }; nodeId = n.id; });
			if (!res.error && nodeId !== null) { UI.select({ kind: K.node, id: nodeId }); UI.say('已在此处新增' + cfg.names.node); }
		}

		// ---- Alt 选择/拖动 ----
		// 按住Alt点这里会选中什么(悬停高亮用，顺序和 altSelect 一致)。
		tool.altPick = function (w) {
			const net = cfg.net(), r = UI.pickR();
			if (S.sel && S.sel.kind === K.seg) {
				const seg = cfg.segOf(S.sel.id), h = seg && handleOf(seg);
				if (h && Math.hypot(h[0] - w[0], h[1] - w[1]) < r) return { kind: K.seg, id: seg.id };
			}
			const n = ME.pickNode(net, w[0], w[1], r);
			if (n) return { kind: K.node, id: n.id };
			const hit = ME.pickRoad(net, w[0], w[1], Math.max(r, 0.6));
			return hit ? { kind: K.seg, id: hit.road.id } : null;
		};
		function altSelect(w, e) {
			const net = cfg.net(), r = UI.pickR();
			// 选中线的曲线把手优先
			if (S.sel && S.sel.kind === K.seg) {
				const seg = cfg.segOf(S.sel.id), h = seg && handleOf(seg);
				if (h && Math.hypot(h[0] - w[0], h[1] - w[1]) < r) { startCtrlDrag(e, seg); return; }
			}
			const n = ME.pickNode(net, w[0], w[1], r);
			if (n) { UI.select({ kind: K.node, id: n.id }); startNodeDrag(e, n); return; }
			const hit = ME.pickRoad(net, w[0], w[1], Math.max(r, 0.6));
			if (hit) { UI.select({ kind: K.seg, id: hit.road.id }); return; }
			UI.select(null);
			// 空白处拖动 = 框选节点
			UI.startDrag(e, {
				type: 'box', x0: w[0], y0: w[1], x1: w[0], y1: w[1], threshold: 4,
				move(p) { this.x1 = p[0]; this.y1 = p[1]; },
				up(p, ev, moved) {
					if (!moved) return;
					const xa = Math.min(this.x0, this.x1), xb = Math.max(this.x0, this.x1), ya = Math.min(this.y0, this.y1), yb = Math.max(this.y0, this.y1);
					const ids = cfg.net().nodes.filter((q) => q.x >= xa && q.x <= xb && q.y >= ya && q.y <= yb).map((q) => q.id);
					UI.select(ids.length ? { kind: K.nodes, ids } : null);
				},
			});
		}
		// 拖节点：遵循面板的吸附开关——地块角点；角度(第14条：让两侧在节点处相切)。城外连接点由moveNode贴回地图边界。
		function startNodeDrag(e, n) {
			const before = UI.snapshot();
			const beforeNet = cfg.netOf(before);
			UI.startDrag(e, {
				type: 'node', id: n.id, threshold: 5, guide: null,
				move(w) {
					let target = w; this.guide = null;
					const corner = O.snapLot ? ME.lotCornerSnap(model(), w, UI.pickR(), cfg.segKey === 'road' ? n.id : null) : null;
					if (corner) target = corner;
					else if (O.snapAngle) { const s = ME.dragNodeSnap(beforeNet, n.id, w, UI.pickR(DRAG_TOL_PX)); if (s) { target = s.point; this.guide = s; } }
					cfg.moveNode(model(), n.id, target[0], target[1]);
					UI.changed(false);
				},
				up(w, ev, moved) { if (moved) UI.commitDrag(before, true); },   // 没拖动=模型没动过，什么都不用做
				cancel() { UI.commitDrag(before, false); },
			});
		}
		// 拖曲线把手：角度开关打开时吸到两端相邻线的切线延长线上(第15条)。
		function startCtrlDrag(e, seg) {
			const before = UI.snapshot();
			UI.startDrag(e, {
				type: 'ctrl', id: seg.id, threshold: 5, guide: null,
				move(w) {
					const cur = cfg.segOf(seg.id); if (!cur) return;
					const s = O.snapAngle ? ME.dragCtrlSnap(cfg.net(), cur, w, UI.pickR(DRAG_TOL_PX)) : null;
					this.guide = s;
					cur.ctrl = s ? [s.point[0], s.point[1]] : [w[0], w[1]];
					UI.changed(false);
				},
				up(w, ev, moved) { if (moved) UI.commitDrag(before, true); },   // 没拖动=模型没动过，什么都不用做
				cancel() { UI.commitDrag(before, false); },
			});
		}

		// ---- 事件 ----
		tool.down = function (w, e) {
			if (e.altKey) { altSelect(w, e); return; }
			if (e.detail === 1) dblPendingBefore = !!tool.pending;
			if (e.detail === 2) { dblSplit(w); return; }
			click(w);
		};
		tool.rightClick = function () { if (tool.pending) { tool.pending = null; return true; } return false; };
		tool.cancel = function () { tool.pending = null; };
		tool.drawing = () => !!tool.pending;
		tool.key = function (e) {
			if ((e.key === 't' || e.key === 'T') && !e.ctrlKey && !e.metaKey && !e.altKey) { tool.setShape(O.shape === 'line' ? 'curve' : 'line'); return true; }
			return false;
		};
		tool.setShape = function (shape) { O.shape = shape; if (tool.pending) tool.pending.ctrl = null; UI.refreshPanels(true); UI.redraw(); };
		// Alt+滚轮：调整下一个新建节点的高度(步长0.5，不再跟地形)。
		tool.wheel = function (e) {
			if (!e.altKey) return false;
			O.zTerrain = false;
			O.z = Math.round((O.z + (e.deltaY < 0 ? 0.5 : -0.5)) * 100) / 100;
			UI.say('节点高度 ' + O.z.toFixed(1)); UI.refreshPanels(true); UI.redraw();
			return true;
		};

		// ---- 覆盖层 ----
		tool.overlay = function (g, m) {
			// 选中线的曲线把手
			if (S.sel && S.sel.kind === K.seg) { const seg = cfg.segOf(S.sel.id), h = seg && handleOf(seg); if (h) V.diamond(g, h[0], h[1]); }
			const d = S.drag;
			if (d && (d.type === 'node' || d.type === 'ctrl') && d.guide) {
				V.guides(g, d.guide.guides, d.guide.point);
				V.ring(g, d.guide.point[0], d.guide.point[1], 5, '#ffd24c', 2);
			}
			if (!m || d) return;
			const u = U(), sp = ME.snapPoint(u, m), bad = !!problem(sp.ref), p = tool.pending;
			const [sx, sy] = UI.toScreen(sp.point[0], sp.point[1]);
			if (p) {
				const end = sp.point, col = cfg.pendingColor ? cfg.pendingColor(p) : '#fff';
				const cs = O.shape === 'curve' && !p.ctrl ? ME.ctrlSnap(u, m) : null;
				g.setLineDash([6, 4]); g.strokeStyle = bad ? '#ff4d4d' : col; g.lineWidth = 2; g.beginPath();
				const [ax, ay] = UI.toScreen(p.a.x, p.a.y); g.moveTo(ax, ay);
				if (O.shape === 'curve' && p.ctrl) { const [cx, cy] = UI.toScreen(p.ctrl[0], p.ctrl[1]); g.quadraticCurveTo(cx, cy, sx, sy); }
				else if (O.shape === 'curve') { const cp = cs ? cs.point : m, [ex, ey] = UI.toScreen(cp[0], cp[1]); g.lineTo(ex, ey); }   // 选控制点阶段：画到(吸附后的)控制点
				else g.lineTo(sx, sy);
				g.stroke(); g.setLineDash([]);
				// 头/尾高度
				V.label(g, 'z' + (p.a.z || 0).toFixed(2), ax + 10, ay - 10, '#ffe9a8', 'left', 12);
				V.label(g, 'z' + previewZ(sp).toFixed(2), sx + 10, sy - 10, '#ffe9a8', 'left', 12);
				// 当前拉出的线的平面长度(1 element = 10m)，放在鼠标左边
				let len = 0;
				if (O.shape === 'curve' && p.ctrl) {
					let prev = [p.a.x, p.a.y];
					for (let k = 1; k <= 32; k++) { const t = k / 32, u1 = 1 - t; const q = [u1 * u1 * p.a.x + 2 * u1 * t * p.ctrl[0] + t * t * end[0], u1 * u1 * p.a.y + 2 * u1 * t * p.ctrl[1] + t * t * end[1]]; len += Math.hypot(q[0] - prev[0], q[1] - prev[1]); prev = q; }
				} else len = Math.hypot(end[0] - p.a.x, end[1] - p.a.y);
				const [mx, my] = UI.toScreen(m[0], m[1]);
				V.label(g, (len * 10).toFixed(1) + ' m', mx - 16, my + 4, '#9ff0b4', 'right', 13);
				// 吸附角度的引导线：直线看终点，曲线在选控制点阶段看控制点。
				const guide = O.shape === 'line' ? sp.angleSnap : cs;
				if (guide) {
					V.guides(g, guide.guides || [guide], guide.point);
					if (O.shape === 'curve') { const [cx, cy] = UI.toScreen(guide.point[0], guide.point[1]); g.fillStyle = '#ffd24c'; g.beginPath(); g.arc(cx, cy, 4, 0, Math.PI * 2); g.fill(); }
				}
			}
			g.setLineDash([]); g.strokeStyle = bad ? '#ff4d4d' : (sp.kind === 'free' ? '#aaa' : '#4cff9e'); g.lineWidth = 2;
			g.beginPath(); g.arc(sx, sy, 7, 0, Math.PI * 2); g.stroke();
		};

		// ---- 面板小部件 ----
		tool.shapeTabs = () => UI.tabs(UI.btn('直线', () => tool.setShape('line'), O.shape === 'line'), UI.btn('曲线', () => tool.setShape('curve'), O.shape === 'curve'));
		// 新建节点的高度：数字 + "地形"开关(打开=用点击处的地形高度)。
		tool.heightRow = function () {
			const input = UI.num(O.z, (v) => { O.z = isNaN(v) ? 0 : v; }, { step: 0.5, disabled: O.zTerrain });
			return UI.row('高度', input, UI.btn('地形', () => { O.zTerrain = !O.zTerrain; UI.refreshPanels(true); }, O.zTerrain, { title: '打开=新节点取点击处的地形高度' }));
		};
		tool.snapChecks = function (list) {
			// 每个开关单独一行，后面跟一句灰字说明。
			return UI.el('div', { class: 'checks col' }, ...list.map(([key, text, tip]) => UI.el('div', { class: 'checkrow' }, UI.check(text, O[key], (v) => { O[key] = v; UI.redraw(); }, { title: tip }), tip ? UI.el('span', { class: 'hint' }, tip) : null)));
		};
		// 已有节点的高度：数字 + "=地形"(设成它所在位置的地形高度)。
		tool.nodeHeightRow = function (n, text) {
			const terrainZ = S.terrain.sampleHeight(n.x, n.y);
			return UI.row(text || '高度',
				UI.num((n.z || 0).toFixed(2), (v) => UI.modelOp(() => { cfg.nodeOf(n.id).z = isNaN(v) ? 0 : v; }), { step: 0.5 }),
				UI.btn('=地形', () => UI.modelOp(() => { const q = cfg.nodeOf(n.id); q.z = S.terrain.sampleHeight(q.x, q.y); }), false, { title: '设成它所在位置的地形高度(' + terrainZ.toFixed(2) + ')' }));
		};
		tool.xyRows = function (n) {
			return [
				UI.row('x', UI.num(n.x.toFixed(2), (v) => { if (!isNaN(v)) UI.modelOp((m) => { cfg.moveNode(m, n.id, v, cfg.nodeOf(n.id).y); }); }, { step: 0.5 })),
				UI.row('y', UI.num(n.y.toFixed(2), (v) => { if (!isNaN(v)) UI.modelOp((m) => { cfg.moveNode(m, n.id, cfg.nodeOf(n.id).x, v); }); }, { step: 0.5 })),
			];
		};
		return tool;
	};
})();
