// 绿化模式：三个子模式——画多边形 / 填充(点一下空地自动围出来) / 连接道路(先点绿化区的一条边，再点一条路)。
// 顶点吸附有六个独立开关，新建和 Alt 拖顶点共用。每条边相邻的地块自动算(core/greens.js)，右栏逐边列出。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, V = UI.view;
	const SNAPS = [['node', '道路节点', '路口/节点(路中心)'], ['road', '道路', '路边线(鼠标所在的那一侧)'], ['lot', '地块角点', ''],
		['green', '绿化区顶点', '已有绿化区的顶点'], ['tnode', '线路节点', ''], ['tconn', '线路', '线路中心线']];
	const SNAP_COLORS = { free: '#aaa', node: '#4cff9e', road: '#4cc9ff', lot: '#ffb347', green: '#7ee08f', tnode: '#ff9ff3', tconn: '#ff9ff3' };
	const O = { mode: 'draw', modId: '', range: ME.FILL_RANGE_DEFAULT, snaps: { node: true, road: true, lot: true, green: true, tnode: true, tconn: true } };
	// pending: 画多边形={pts:[[x,y]...]}；连接道路={linkGreen, edge}
	const tool = UI.tools.green = { pending: null };
	const greenOf = (id) => ME.greenOf(S.model, id);

	// 落点：靠近第一个点(至少3个点)=闭合；否则按开关吸附。
	function snapAt(w, exclude) {
		const ring = tool.pending && tool.pending.pts ? tool.pending.pts : [];
		if (!exclude && ring.length >= 3 && Math.hypot(w[0] - ring[0][0], w[1] - ring[0][1]) <= UI.pickR(10)) return { point: ring[0].slice(), close: true, kind: 'green' };
		const sp = ME.greenSnap(S.model, w, O.snaps, UI.pickR(), exclude);
		return { point: sp.point, close: false, kind: sp.kind };
	}
	function drawClick(w) {
		if (!tool.pending || !tool.pending.pts) tool.pending = { pts: [] };
		const ring = tool.pending.pts, sp = snapAt(w);
		if (sp.close) {
			if (!ME.canCloseGreen(ring)) { UI.say('不能闭合：边自相交或面积为0'); return; }
			const pts = ring.map((q) => q.slice());
			tool.pending = null;
			const res = UI.modelOp((m) => ({ green: ME.addGreen(m, pts, O.modId) }));
			if (res.green) UI.select({ kind: 'green', id: res.green.id });
			return;
		}
		if (!ME.canAppendVertex(ring, sp.point)) { UI.say('这条边会和已画的边相交'); return; }
		ring.push(sp.point);
	}
	function linkClick(w) {
		const m = S.model, r = UI.pickR(), p = tool.pending && tool.pending.linkGreen !== undefined ? tool.pending : null;
		if (p) {
			const hit = ME.pickRoad(m, w[0], w[1], Math.max(r, 0.6));
			if (hit) {
				tool.pending = null;
				UI.modelOp((mm) => { const gr = ME.greenOf(mm, p.linkGreen); if (!gr) return { error: '绿化已不存在' }; ME.setGreenLink(gr, p.edge, ME.roadOf(mm, hit.road.id), hit.t, hit.x, hit.y); });
				UI.say('已把绿化的这条边连到 ' + (hit.road.name || ('路' + hit.road.id)));
				return;
			}
		}
		const e = ME.pickGreenEdge(m, w[0], w[1], r);
		if (e) { tool.pending = { linkGreen: e.green.id, edge: e.edge }; UI.select({ kind: 'green', id: e.green.id }); }
		else UI.say(p ? '点一条路(或点别的绿化边重新选)' : '先点绿化区的一条边');
	}
	// 填充：点一下空地，自动把"路边/地块边/已有绿化/地面线路/地图边界"围出来的那一块建成绿化区。
	function fillClick(w) {
		const res = ME.fillGreenAt(S.model, w[0], w[1], { range: O.range });
		if (res.error) {
			UI.say(res.error);
			if (res.refs && res.refs.length) { S.flash = { refs: res.refs.map((r) => ({ kind: r[0], id: r[1] })), at: null, t0: performance.now() }; UI.redraw(); }
			return;
		}
		fillPreview = null;
		const out = UI.modelOp((m) => ({ green: ME.addGreen(m, res.pts, O.modId) }));
		if (out.green) { UI.select({ kind: 'green', id: out.green.id }); UI.say(`已填充：${res.pts.length} 个顶点，面积 ${(res.area * 100).toFixed(0)} m²`); }
	}

	// ---- Alt：拖顶点 / 选绿化区 ----
	// 鼠标下的顶点(选中的绿化区优先)：{gr, index}
	function vertexAt(w) {
		const m = S.model, r = UI.pickR();
		let hit = null;
		const order = m.greens.slice().sort((a, b) => (S.sel && S.sel.kind === 'green' ? (b.id === S.sel.id) - (a.id === S.sel.id) : 0));
		for (const gr of order) {
			gr.pts.forEach((p, i) => { const d = Math.hypot(p[0] - w[0], p[1] - w[1]); if (d <= r && (!hit || d < hit.d)) hit = { gr, index: i, d }; });
			if (hit) break;
		}
		return hit;
	}
	// 按住Alt点这里会选中什么(悬停高亮用)：顶点(可以拖) > 边 > 里面。
	tool.altPick = function (w) {
		const hit = vertexAt(w);
		if (hit) return { kind: 'green', id: hit.gr.id, vertex: hit.index };
		const edge = ME.pickGreenEdge(S.model, w[0], w[1], UI.pickR()), gr = edge ? edge.green : ME.pickGreen(S.model, w[0], w[1]);
		return gr ? { kind: 'green', id: gr.id } : null;
	};
	function altDown(w, e) {
		const m = S.model, r = UI.pickR();
		const hit = vertexAt(w);
		if (hit) {
			UI.select({ kind: 'green', id: hit.gr.id });
			const before = UI.snapshot(), id = hit.gr.id, index = hit.index;
			UI.startDrag(e, {
				type: 'gvertex', threshold: 5, snap: null,
				move(p) {
					const gr = greenOf(id); if (!gr) return;
					const sp = snapAt(p, { greenId: id, index });
					this.snap = sp;
					gr.pts[index] = [sp.point[0], sp.point[1]];
					UI.changed(false);
				},
				up(p, ev, moved) {
					const gr = greenOf(id);
					if (moved && gr && (ME.ringSelfIntersects(gr.pts) || Math.abs(ME.greenSignedArea(gr.pts)) < 1e-6)) { UI.commitDrag(before, false); UI.say('拖到这里边会自相交，已放回原处'); return; }
					if (moved) UI.commitDrag(before, true);
				},
				cancel() { UI.commitDrag(before, false); },
			});
			return;
		}
		const edge = ME.pickGreenEdge(m, w[0], w[1], r), gr = edge ? edge.green : ME.pickGreen(m, w[0], w[1]);
		UI.select(gr ? { kind: 'green', id: gr.id } : null);
	}

	tool.stateKey = () => JSON.stringify(O);
	tool.setMode = function (mode) { O.mode = mode; tool.pending = null; fillPreview = null; UI.refreshPanels(true); UI.redraw(); };
	tool.down = function (w, e) {
		if (e.altKey) { altDown(w, e); return; }
		if (O.mode === 'link') linkClick(w); else if (O.mode === 'fill') fillClick(w); else drawClick(w);
	};
	// 右键：画多边形时退回一个顶点(退完最后一个才结束绘制)；连接道路时取消已选的边。
	function stepBack() {
		const p = tool.pending;
		if (!p) return false;
		if (p.pts) { p.pts.pop(); if (!p.pts.length) tool.pending = null; } else tool.pending = null;
		return true;
	}
	tool.rightClick = stepBack;
	tool.key = function (e) { return e.key === 'Backspace' && !!tool.pending && stepBack(); };
	tool.cancel = function () { tool.pending = null; };
	tool.drawing = () => !!tool.pending;

	let fillPreview = null;   // {x, y, t, res}
	tool.overlay = function (g, m) {
		const model = S.model, d = S.drag;
		if (d && d.type === 'gvertex' && d.snap) { V.ring(g, d.snap.point[0], d.snap.point[1], 7, SNAP_COLORS[d.snap.kind] || '#aaa', 2); return; }
		if (!m) return;
		if (O.mode === 'fill') {
			// 悬停预览：鼠标停一下(或移动超过几个像素)才重算，免得每动一下都跑一遍多边形运算。
			const now = performance.now(), fp = fillPreview;
			if (!fp || (Math.hypot(fp.x - m[0], fp.y - m[1]) > UI.pickR(3) && now - fp.t > 80)) fillPreview = { x: m[0], y: m[1], t: now, res: ME.fillGreenAt(model, m[0], m[1], { range: O.range }) };
			const res = fillPreview.res, [sx, sy] = UI.toScreen(m[0], m[1]);
			if (res.pts) { V.poly(g, res.pts, true); g.fillStyle = '#3fae5a66'; g.fill(); g.setLineDash([6, 4]); g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.stroke(); g.setLineDash([]); V.label(g, `点击填充 ${(res.area * 100).toFixed(0)} m²`, sx + 14, sy - 10, '#9ff0b4', 'left', 12); }
			else V.label(g, res.error, sx + 14, sy - 10, '#ffb3b3', 'left', 12);
			return;
		}
		if (O.mode === 'link') {
			const p = tool.pending && tool.pending.linkGreen !== undefined ? tool.pending : null;
			const edgeLine = (gr, edge, color, w) => { g.setLineDash([]); g.strokeStyle = color; g.lineWidth = w; V.poly(g, [gr.pts[edge], gr.pts[(edge + 1) % gr.pts.length]]); g.stroke(); };
			const hov = ME.pickGreenEdge(model, m[0], m[1], UI.pickR());
			if (hov) edgeLine(hov.green, hov.edge, '#ffffffaa', 4);
			if (p) {
				const gr = greenOf(p.linkGreen);
				if (gr && gr.pts[p.edge]) edgeLine(gr, p.edge, '#4cc9ff', 4.5);
				const road = ME.pickRoad(model, m[0], m[1], Math.max(UI.pickR(), 0.6));
				if (road) V.drawRef(g, { kind: 'road', id: road.road.id }, { color: '#4cc9ff', width: 3 });
			}
			return;
		}
		const ring = tool.pending && tool.pending.pts ? tool.pending.pts : null, sp = snapAt(m);
		if (ring && ring.length) {
			g.setLineDash([]); g.strokeStyle = '#7ee08f'; g.lineWidth = 2; V.poly(g, ring); g.stroke();
			const bad = sp.close ? !ME.canCloseGreen(ring) : !ME.canAppendVertex(ring, sp.point);
			g.setLineDash([6, 4]); g.strokeStyle = bad ? '#e5534b' : '#fff'; V.poly(g, [ring[ring.length - 1], sp.point]); g.stroke(); g.setLineDash([]);
			g.fillStyle = '#fff'; for (const q of ring) { const [sx, sy] = UI.toScreen(q[0], q[1]); g.beginPath(); g.arc(sx, sy, 3.5, 0, Math.PI * 2); g.fill(); }
			if (ring.length >= 3) V.ring(g, ring[0][0], ring[0][1], 8, sp.close ? '#4cff9e' : '#7ee08f', 2);
		}
		V.ring(g, sp.point[0], sp.point[1], 7, sp.close ? '#4cff9e' : SNAP_COLORS[sp.kind], 2);
	};

	// ---- 面板 ----
	const idList = () => UI.el('datalist', { id: 'greenIdList' }, UI.el('option', { value: 'green_park' }));
	tool.left = function (box) {
		box.append(UI.tips('green', [
			'画多边形：依次点顶点，鼠标靠近第一个点(出现绿圈)再点一下 = 闭合。可以是凹多边形，边不能自交。',
			'右键 / Backspace = 退回一个顶点(退完最后一个才结束)，Esc = 取消整条。',
			'填充：点一下空地，自动以路边、地块边、已有绿化区、地面线路、地图边界为界围出来；鼠标悬停会先画出预览。',
			'连接道路：先点绿化区的一条边(变蓝)，再点一条路。连了路的绿化区才有行人入口。',
			'按住 Alt：点 = 选绿化区；拖顶点 = 移动(用和新建相同的吸附开关)。Delete 删除。',
		]));
		box.append(UI.tabs(UI.btn('画多边形', () => tool.setMode('draw'), O.mode === 'draw'), UI.btn('填充', () => tool.setMode('fill'), O.mode === 'fill'), UI.btn('连接道路', () => tool.setMode('link'), O.mode === 'link')));
		box.append(UI.row('green id', UI.text(O.modId, (v, i) => { O.modId = v; i.value = v; }, { list: 'greenIdList', placeholder: '空=按权重随机' }), idList()));
		box.append(UI.hint('新建的绿化区用这个 id；留空=游戏按权重随机选 green mod。'));
		if (O.mode === 'fill') {
			box.append(UI.h('填充范围上限'));
			box.append(UI.row('范围', UI.num(O.range * 10, (v) => { O.range = UI.clamp((v || ME.FILL_RANGE_DEFAULT * 10) / 10, 1, ME.FILL_RANGE_MAX); fillPreview = null; UI.refreshPanels(true); }, { step: 100, min: 10, max: ME.FILL_RANGE_MAX * 10 }), UI.hint(`米(最大 ${ME.FILL_RANGE_MAX * 10})`)));
			box.append(UI.hint('以点击处为中心这么远以内找边界；空地没围起来或比这还大就拒绝。空地中间有孤立的地块/路时不能填(绿化区不能带洞)。'));
		}
		if (O.mode !== 'fill') box.append(UI.h('顶点吸附(新建和 Alt 拖动都用)'), UI.el('div', { class: 'checks col' }, ...SNAPS.map(([key, text, tip]) => UI.el('div', { class: 'checkrow' }, UI.check(text, O.snaps[key], (v) => { O.snaps[key] = v; UI.redraw(); }, { title: tip || null }), tip ? UI.el('span', { class: 'hint' }, tip) : null))));
	};
	tool.right = function (box) {
		const m = S.model, sel = S.sel;
		box.append(UI.h('选中'));
		if (!sel || sel.kind !== 'green' || !UI.selExists(sel)) { box.append(UI.hint('无。按住 Alt 点绿化区。')); return; }
		const gr = greenOf(sel.id), area = Math.abs(ME.greenSignedArea(gr.pts));
		box.append(UI.el('div', null, `绿化 ${gr.id}  ${gr.pts.length} 个顶点  ${(area * 100).toFixed(0)} m²`));
		if (ME.ringSelfIntersects(gr.pts)) box.append(UI.el('div', { class: 'warn' }, '边自相交，导出时会被跳过'));
		box.append(UI.row('green id', UI.text(gr.modId || '', (v) => UI.modelOp(() => { greenOf(gr.id).modId = v; }), { list: 'greenIdList', placeholder: '空=按权重随机' }), idList()));
		// 每条边：相邻的地块(自动算，随路网保存) + 连接的路
		const adj = ME.greenAdjacency(m, gr), linkOf = new Map(gr.links.map((l) => [l.edge, l]));
		box.append(UI.h(`边(${gr.pts.length})：相邻地块 / 连接的路`));
		if (!gr.links.length) box.append(UI.hint('没有连路：只做景观，不能用地址导航。用"连接道路"接入。'));
		for (let e = 0; e < gr.pts.length; e++) {
			const link = linkOf.get(e), hit = link ? ME.resolveGreenLink(m, link) : null;
			if (adj[e] === null && !link) continue;
			const a = gr.pts[e], b = gr.pts[(e + 1) % gr.pts.length];
			const kids = [UI.el('span', { class: 'dim' }, '边' + e)];
			if (adj[e] !== null) kids.push(UI.el('span', { class: 'grow', title: '点击定位到这块地' }, '地块 ' + adj[e]));
			else kids.push(UI.el('span', { class: 'grow dim' }, '—'));
			if (link) {
				kids.push(UI.el('span', { class: hit ? '' : 'bad' }, '→ ' + (hit ? (hit.road.name || ('路' + hit.road.id)) : '(路已不存在)')));
				kids.push(UI.btn('断开', (ev) => { ev.stopPropagation(); UI.modelOp(() => { ME.removeGreenLink(greenOf(gr.id), e); }); }));
			}
			box.append(UI.item(kids, () => { if (adj[e] !== null) UI.focus([{ kind: 'lot', id: adj[e] }], [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2]); else UI.focus([], [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2]); }));
		}
		if (adj.every((v) => v === null) && !gr.links.length) box.append(UI.hint('没有贴着地块的边。'));
		box.append(UI.btn('删除绿化', UI.deleteSelection));
	};
})();
