// 地图编辑器界面主干：全局状态、撤销/重做、派生数据缓存、视图变换、鼠标键盘分发、选择/删除/定位、文件读写。
// 纯逻辑都在 core/(window.ME)；这里只管界面状态。各模式的交互在 ui/tools/*.js，绘制在 ui/view2d.js，面板在 ui/panels.js。
(function () {
	'use strict';
	const ME = window.ME;
	const UI = window.UI = {};
	const $ = UI.$ = (id) => document.getElementById(id);
	const clamp = UI.clamp = (v, a, b) => Math.max(a, Math.min(b, v));
	const lsGet = UI.lsGet = (k, d) => { try { const v = localStorage.getItem(k); return v === null ? d : v; } catch (e) { return d; } };
	const lsSet = UI.lsSet = (k, v) => { try { localStorage.setItem(k, String(v)); } catch (e) { /* 隐私模式下存不了就算了 */ } };

	// ======================= 状态 =======================
	const S = UI.S = {
		terrain: new ME.Terrain(1024, 1024),
		model: ME.newModel(1024, 1024),
		view: { scale: 3, ox: 20, oy: 20 },
		mode3d: false,
		tool: 'select',            // select / terrain / road / lot / green / transit
		sel: null,                 // {kind, id, ...}，kind: node nodes road lot preset green tnode tnodes tconn tloop bline bstop
		hover: null,               // 鼠标悬停、点一下就会被选中的元素(同sel的形状)：选择模式下一直有；其它模式按住Alt才有
		alt: false,                // Alt 是否按着(非选择模式下按住Alt=在选择)
		mouse: null,               // 鼠标的世界坐标(不在画布上=null)
		drag: null,                // 进行中的拖拽 {type, move(w,e), up(w,e), ...}
		flash: null,               // 点警告/列表项后的闪烁提示 {refs, t0}
		warnings: [],
		files: { terrain: null, roadnet: null },
		// 显示开关(顶栏)：等高线(+间距)、水面、可建设视图、CPU渲染。只影响显示，不改数据。
		show: { contour: true, contourStep: 5, water: true, build: false, cpu: lsGet('me_cpuRender', '1') !== '0' },
		colors: {},                // 地形字符串→自定义颜色
		terrainVersion: 0,         // 地形数据每改一次+1(等高线/底图缓存用)
		geomRev: 0,                // 模型(含拖动中的坐标变化)每改一次+1(派生数据和要素层缓存用)
		dirty: { base: true, scene: true, over: true, d3: true },
	};
	const HISTORY_LIMIT = 80;
	const hist = UI.hist = { undo: [], redo: [] };

	UI.tools = {};                               // id → 工具对象，见 ui/tools/*.js
	UI.TOOL_ORDER = [['select', '选择'], ['terrain', '地形'], ['road', '路网'], ['lot', '地块'], ['green', '绿化'], ['transit', '线路']];
	UI.tool = () => UI.tools[S.tool];
	UI.ctxHeight = () => ({ height: (x, y) => S.terrain.sampleHeight(x, y) });

	let sayTimer = 0;
	UI.say = function (text) {
		const m = $('msg'); m.textContent = text; m.style.display = 'block';
		clearTimeout(sayTimer); sayTimer = setTimeout(() => { m.style.display = 'none'; }, 3500);
	};

	// ======================= 改动通知 =======================
	// 模型内容变了(增删改、撤销、拖动中的坐标变化)：派生数据作废，要素层/覆盖层/3D重画。
	// structural=false 表示只是拖动中的坐标变化(不重建面板、不重新排警告检查)。
	UI.changed = function (structural) {
		S.geomRev++;
		S.dirty.scene = S.dirty.over = S.dirty.d3 = true;
		if (structural !== false) { UI.scheduleWarnings(); UI.refreshPanels(); }
	};
	UI.redraw = function () { S.dirty.over = true; };            // 只是鼠标预览/选中高亮变了
	// 视图(平移/缩放)变了：底图和覆盖层重画；要素层自己比较"上次渲染时的视图"，决定立刻重画还是先把旧图平移/缩放顶着(见 view2d.js)。
	UI.viewChanged = function () { S.dirty.base = S.dirty.over = true; };

	// ======================= 撤销/重做 =======================
	// 模型动作只存"改之前"的快照：撤销时把当前模型对象换进去当"改之后"，重做再换回来，每步只克隆一次。
	function pushAction(a) { hist.undo.push(a); if (hist.undo.length > HISTORY_LIMIT) hist.undo.shift(); hist.redo = []; ME.touch(); UI.changed(); }
	UI.pushAction = pushAction;
	function applyAction(a, undo) {
		if (a.kind === 'multi') { for (const x of (undo ? a.list.slice().reverse() : a.list)) applyAction(x, undo); }
		else if (a.kind === 't') { S.terrain.applyCells(a.indices, undo ? a.before : a.after); UI.terrainCellsChanged(a.indices); }
		else if (a.kind === 'm') {
			if (undo) { a.after = S.model; S.model = a.before; } else { a.before = S.model; S.model = a.after; }
		}
	}
	function afterHistory() {
		ME.touch();
		const tool = UI.tool(); if (tool && tool.cancel) tool.cancel();
		if (S.sel && !UI.selExists(S.sel)) S.sel = null;
		S.hover = null;
		UI.changed();
	}
	UI.undo = function () { const a = hist.undo.pop(); if (!a) return; applyAction(a, true); hist.redo.push(a); afterHistory(); };
	UI.redo = function () { const a = hist.redo.pop(); if (!a) return; applyAction(a, false); hist.undo.push(a); afterHistory(); };
	UI.clearHistory = function () { hist.undo = []; hist.redo = []; };

	// 对模型做一次可撤销的修改；fn 返回 {error} 则整体回滚并提示。
	UI.modelOp = function (fn) {
		const before = ME.cloneModel(S.model);
		let result;
		try { result = fn(S.model); } catch (e) { console.error(e); result = { error: String(e && e.message || e) }; }
		if (result && result.error) { S.model = before; ME.touch(); UI.say(result.error); UI.changed(); return result; }
		pushAction({ kind: 'm', before });
		return result || {};
	};
	// 拖拽开始时拿一份快照，松手时：真的动了就进撤销栈，没动就丢掉。
	UI.snapshot = () => ME.cloneModel(S.model);
	UI.commitDrag = function (before, moved) {
		if (moved) pushAction({ kind: 'm', before });
		else { S.model = before; ME.touch(); UI.changed(); }
	};

	// ======================= 派生数据(按 geomRev 缓存) =======================
	// 路段展开数、地块信息、预设落位、公交行车图：都是"模型没变就不重算"。拖动中 geomRev 每帧都变，这些会跟着重算(量都不大)。
	const D = UI.D = {};
	const cache = new Map();
	function derive(name, make) {
		const stamp = S.geomRev + ':' + S.terrainVersion;
		const hit = cache.get(name);
		if (hit && hit.stamp === stamp) return hit.value;
		const value = make();
		cache.set(name, { stamp, value });
		return value;
	}
	// 用户roadId → 展开后的段数占位数组(只有长度有意义)：地块边界路要求"只有1段"。贴合地形的路段数取决于地形。
	D.pieces = () => derive('pieces', () => ME.roadPieceMap(S.model, UI.ctxHeight()));
	// [{lot, info(describeLot), inner(缩进后的4个角)|null}]
	D.lots = () => derive('lots', () => {
		const pieces = D.pieces(), out = [];
		for (const lot of S.model.lots) {
			const info = ME.describeLot(S.model, lot, pieces);
			if (info) out.push({ lot, info, inner: ME.insetCorners(info.corners, info.directions.map((d) => d.margin)) });
		}
		return out;
	});
	D.lotInfo = (id) => D.lots().find((l) => l.lot.id === id) || null;
	// lotId → replayPresets 的结果(没有预设/缩进吃光=null)
	D.replays = () => derive('replays', () => {
		const pieces = D.pieces(), out = new Map();
		for (const lot of S.model.lots) out.set(lot.id, ME.replayPresets(S.model, lot, pieces));
		return out;
	});
	// presetId → {id, lotId, modId, poly, cx, cy}
	D.presets = () => derive('presets', () => ME.presetPlacements(S.model, D.pieces()));
	// 公交：行车图 + 站到站路径缓存
	D.bus = () => derive('bus', () => ({ graph: ME.busDriveGraph(S.model), paths: new Map() }));
	const busKey = (s) => s.road + ':' + s.t.toFixed(5) + ':' + s.side;
	D.busHop = function (A, B) {
		const c = D.bus(), key = busKey(A) + '>' + busKey(B);
		if (!c.paths.has(key)) c.paths.set(key, ME.busPath(S.model, A, B, c.graph));
		return c.paths.get(key);
	};
	D.busLineHops = (line) => line.stops.map((s, i) => D.busHop(s, line.stops[(i + 1) % line.stops.length]));
	// 被线路环用作车站的预设：presetId → [{loop, index}]
	D.stationUses = () => derive('stationUses', () => {
		const out = new Map();
		for (const l of S.model.transit.loops) l.items.forEach((it, index) => {
			if (it.kind !== 'preset') return;
			if (!out.has(it.ref)) out.set(it.ref, []);
			out.get(it.ref).push({ loop: l, index });
		});
		return out;
	});

	// ======================= 警告检查(空闲时跑，拖动中不跑) =======================
	let warnTimer = 0;
	UI.scheduleWarnings = function () {
		clearTimeout(warnTimer);
		warnTimer = setTimeout(function run() {
			if (S.drag) { warnTimer = setTimeout(run, 300); return; }
			const go = () => {
				try { S.warnings = ME.exportRoadnet(S.model, S.terrain).warnings; }
				catch (e) { console.error(e); S.warnings = [new ME.Warning('检查失败：' + e.message)]; }
				UI.refreshWarnings();
			};
			if (window.requestIdleCallback) window.requestIdleCallback(go, { timeout: 800 }); else go();
		}, 450);
	};

	// ======================= 视图 =======================
	UI.toWorld = (sx, sy) => [(sx - S.view.ox) / S.view.scale, (sy - S.view.oy) / S.view.scale];
	UI.toScreen = (x, y) => [x * S.view.scale + S.view.ox, y * S.view.scale + S.view.oy];
	UI.pickR = (px) => (px === undefined ? 9 : px) / S.view.scale;     // 屏幕像素 → 地图单位
	UI.centerSize = () => { const r = $('center').getBoundingClientRect(); return [r.width, r.height]; };
	UI.fitView = function () {
		const [w, h] = UI.centerSize();
		S.view.scale = Math.max(0.2, Math.min(w / S.terrain.w, h / S.terrain.h) * 0.95);
		S.view.ox = (w - S.terrain.w * S.view.scale) / 2; S.view.oy = (h - S.terrain.h * S.view.scale) / 2;
		UI.viewChanged();
	};
	function zoomAt(sx, sy, factor) {
		const [wx, wy] = UI.toWorld(sx, sy);
		S.view.scale = clamp(S.view.scale * factor, 0.15, 80);
		S.view.ox = sx - wx * S.view.scale; S.view.oy = sy - wy * S.view.scale;
		UI.viewChanged();
	}

	// ======================= 元素引用：存在性 / 包围盒 / 所属模式 =======================
	const M = () => S.model;
	UI.findPreset = function (id) {
		for (const lot of M().lots) { const p = (lot.presets || []).find((q) => q.id === id); if (p) return { lot, preset: p }; }
		return null;
	};
	UI.selExists = function (sel) {
		if (!sel) return false;
		const m = M();
		switch (sel.kind) {
			case 'nodes': return sel.ids.some((id) => !!ME.nodeOf(m, id));
			case 'tnodes': return sel.ids.some((id) => !!ME.tNodeOf(m, id));
			case 'node': return !!ME.nodeOf(m, sel.id);
			case 'road': return !!ME.roadOf(m, sel.id);
			case 'lot': return m.lots.some((l) => l.id === sel.id);
			case 'preset': return !!UI.findPreset(sel.id);
			case 'green': return !!ME.greenOf(m, sel.id);
			case 'tnode': return !!ME.tNodeOf(m, sel.id);
			case 'tconn': return !!ME.tConnOf(m, sel.id);
			case 'tloop': return !!ME.tLoopOf(m, sel.id);
			case 'bline': return !!ME.busLineOf(m, sel.id);
			case 'bstop': return !!ME.busStopOf(m, sel.id);
		}
		return false;
	};
	// 元素占的世界坐标点集(定位/高亮用)，不存在返回null。
	UI.refPoints = function (ref) {
		const m = M();
		const geomPts = (net, r) => { const g = ME.roadGeom(net, r); return g ? g.poly.map((p) => [p.x, p.y]) : null; };
		switch (ref.kind) {
			case 'node': { const n = ME.nodeOf(m, ref.id); return n ? [[n.x, n.y]] : null; }
			case 'tnode': { const n = ME.tNodeOf(m, ref.id); return n ? [[n.x, n.y]] : null; }
			case 'nodes': return ref.ids.map((id) => ME.nodeOf(m, id)).filter(Boolean).map((n) => [n.x, n.y]);
			case 'tnodes': return ref.ids.map((id) => ME.tNodeOf(m, id)).filter(Boolean).map((n) => [n.x, n.y]);
			case 'road': { const r = ME.roadOf(m, ref.id); return r ? geomPts(m, r) : null; }
			case 'tconn': { const c = ME.tConnOf(m, ref.id); return c ? geomPts(ME.transitView(m), c) : null; }
			case 'lot': { const li = D.lotInfo(ref.id); return li ? (li.inner || li.info.corners).map((c) => [c[0], c[1]]) : null; }   // 缩进后的矩形(画出来的那一块)
			case 'preset': { const p = D.presets().get(ref.id); return p ? p.poly : null; }
			case 'green': { const g = ME.greenOf(m, ref.id); return g ? g.pts : null; }
			case 'tloop': {
				const l = ME.tLoopOf(m, ref.id); if (!l) return null;
				const pts = [];
				for (const seg of ME.loopSegments(m, l, D.presets())) for (const p of seg.pts) pts.push(p);
				return pts.length ? pts : null;
			}
			case 'bline': {
				const l = ME.busLineOf(m, ref.id); if (!l) return null;
				const pts = [];
				D.busLineHops(l).forEach((hop, i) => { if (hop) for (const p of hop.pts) pts.push(p); else { const sp = ME.busStopPoint(m, l.stops[i]); if (sp) pts.push([sp.x, sp.y]); } });
				return pts.length ? pts : null;
			}
			case 'bstop': { const h = ME.busStopOf(m, ref.id); const p = h && ME.busStopPoint(m, h.stop); return p ? [[p.x, p.y]] : null; }
		}
		return null;
	};
	// 元素归哪个模式(+线路子模式)。被线路环当车站的预设归"线路环"，其余预设归地块。
	UI.modeOf = function (sel) {
		switch (sel.kind) {
			case 'node': case 'nodes': case 'road': return { tool: 'road' };
			case 'lot': case 'preset': return { tool: 'lot' };
			case 'green': return { tool: 'green' };
			case 'tnode': case 'tnodes': case 'tconn': return { tool: 'transit', sub: 'line' };
			case 'tloop': return { tool: 'transit', sub: 'loop' };
			case 'bline': case 'bstop': return { tool: 'transit', sub: 'bus' };
		}
		return null;
	};
	// 元素的称呼(悬停提示用)。
	const REF_NAMES = { node: '道路节点', nodes: '道路节点', road: '道路', lot: '地块', preset: '预设', green: '绿化区', tnode: '线路节点', tnodes: '线路节点', tconn: '线路连线', tloop: '线路环', bline: '公交线', bstop: '公交站' };
	UI.refName = (ref) => (REF_NAMES[ref.kind] || ref.kind) + (ref.id !== undefined ? ' ' + ref.id : '') + (ref.vertex !== undefined ? ' 顶点' : '');
	// 非选择模式下按住Alt=在选择：把"点一下会选中什么"算出来放进 S.hover，覆盖层按和选择模式一样的样子高亮。
	// 各工具用 altPick(w) 回答(没有这个函数的模式，比如地形，按Alt没有选择这回事)。
	UI.updateAltHover = function (w, alt) {
		if (S.tool === 'select') return;
		const tool = UI.tool();
		alt = !!alt && !!(tool && tool.altPick);
		const hit = alt && w && !S.drag ? tool.altPick(w) : null;
		if (alt === S.alt && JSON.stringify(hit) === JSON.stringify(S.hover)) return;
		S.alt = alt; S.hover = hit; S.dirty.over = true;
	};
	// 选中一个元素。jump=true 时切到它所属的模式(选择模式点选、点警告、点列表项)。
	UI.select = function (sel, jump) {
		S.sel = sel;
		if (sel && jump) {
			const mode = UI.modeOf(sel);
			if (mode) { if (mode.sub) UI.tools.transit.setSub(mode.sub, true); if (S.tool !== mode.tool) UI.setTool(mode.tool, true); }
		}
		S.dirty.over = true;
		UI.refreshPanels();
	};
	// 把元素放到屏幕中间(必要时缩放到能看全)并闪烁提示。refs: [{kind,id}...]；at: [x,y] 可选(警告里的位置)。
	UI.focus = function (refs, at) {
		let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
		const add = (p) => { x0 = Math.min(x0, p[0]); y0 = Math.min(y0, p[1]); x1 = Math.max(x1, p[0]); y1 = Math.max(y1, p[1]); };
		for (const r of refs || []) { const pts = UI.refPoints(r); if (pts) pts.forEach(add); }
		if (at) add(at);
		if (x0 > x1) return;
		if (S.mode3d) UI.setMode3d(false);
		const [w, h] = UI.centerSize();
		const spanX = Math.max(x1 - x0, 1e-6), spanY = Math.max(y1 - y0, 1e-6);
		// 元素太大看不全就缩小；太小(几个像素)就放大到一个舒服的比例；否则保持当前缩放只平移。
		const fit = Math.min(w / spanX, h / spanY) * 0.6;
		let scale = S.view.scale;
		if (scale > fit) scale = fit;
		if (Math.max(spanX, spanY) * scale < 60) scale = Math.min(fit, Math.max(scale, 8));
		S.view.scale = clamp(scale, 0.15, 80);
		S.view.ox = w / 2 - (x0 + x1) / 2 * S.view.scale; S.view.oy = h / 2 - (y0 + y1) / 2 * S.view.scale;
		S.flash = { refs: (refs || []).slice(), at: at || null, t0: performance.now() };
		UI.viewChanged();
	};
	// 点警告/列表项：选中第一个还存在的元素(并切模式)，再定位闪烁。
	UI.jumpTo = function (refs, at) {
		const live = (refs || []).filter((r) => UI.selExists(r));
		if (live.length) {
			const first = live[0];
			UI.select(first.kind === 'preset' ? Object.assign({ lotId: (UI.findPreset(first.id) || { lot: {} }).lot.id }, first) : Object.assign({}, first), true);
		}
		UI.focus(live, at);
	};

	UI.deleteSelection = function () {
		const sel = S.sel;
		if (!sel || !UI.selExists(sel)) return;
		S.sel = null;
		UI.modelOp((m) => {
			switch (sel.kind) {
				case 'nodes': for (const id of sel.ids) ME.deleteNode(m, id); break;        // 框选的节点：连着的路、地块一起删
				case 'tnodes': for (const id of sel.ids) ME.deleteTNode(m, id); break;
				case 'road': ME.deleteRoad(m, sel.id); break;
				case 'node': ME.deleteNode(m, sel.id); break;
				case 'green': ME.deleteGreen(m, sel.id); break;
				case 'tnode': ME.deleteTNode(m, sel.id); break;
				case 'tconn': ME.deleteTConn(m, sel.id); break;
				case 'tloop': ME.deleteTLoop(m, sel.id); break;
				case 'bstop': ME.deleteBusStop(m, sel.id); break;
				case 'bline': ME.deleteBusLine(m, sel.id); break;
				case 'preset': for (const l of m.lots) l.presets = (l.presets || []).filter((p) => p.id !== sel.id); ME.cleanupTransit(m); break;
				case 'lot': m.lots = m.lots.filter((l) => l.id !== sel.id); ME.cleanup(m); ME.cleanupTransit(m); break;
			}
		});
	};

	// ======================= 模式切换 =======================
	UI.setTool = function (id, keepSel) {
		const old = UI.tool();
		if (old && old.cancel) old.cancel();
		S.tool = id; S.hover = null; S.alt = false;
		if (!keepSel) { const mode = S.sel && UI.modeOf(S.sel); if (id !== 'select' && (!mode || mode.tool !== id)) S.sel = null; }
		const tool = UI.tool();
		if (tool && tool.enter) tool.enter();
		S.dirty.scene = S.dirty.over = true;
		UI.refreshPanels(); UI.renderTabs();
	};

	// ======================= 地形改动 =======================
	// 地形格子变了：底图局部重涂 + 等高线失效。笔画进行中频繁调用，所以这里不动派生数据；笔画结束时由工具调 UI.changed()。
	UI.terrainCellsChanged = function (indices) { UI.view.markTerrainCells(indices); S.terrainVersion++; S.dirty.base = S.dirty.d3 = true; };
	// 地块足迹锁到地形上：笔刷/一键整理都不会改它们的高度。
	UI.syncTerrainLock = function () { S.terrain.locked = ME.lotLockMask(S.model, S.terrain); };
	// 把地块足迹抹平到地块高度(避开别的地块的足迹)，返回可进撤销栈的地形动作(没改动=null)。占位分区不抹。
	UI.flattenLotAction = function (lot) {
		if (lot.area === 'AREA_PLACEHOLDER') return null;
		const T = S.terrain;
		const locked = ME.lotLockMask(S.model, T, lot.id);
		T.beginStroke();
		ME.flattenLotTerrain(T, S.model, lot, locked);
		if (T.stroke && T.stroke.before.size) UI.terrainCellsChanged(Array.from(T.stroke.before.keys()));
		const a = T.endStroke();
		return a ? Object.assign({ kind: 't' }, a) : null;
	};

	// ======================= 文件读写 =======================
	async function openFile(accept) {
		if (window.showOpenFilePicker) {
			try {
				const [handle] = await window.showOpenFilePicker({ types: [{ description: accept.name, accept: { 'application/octet-stream': accept.ext } }] });
				const file = await handle.getFile();
				return { name: file.name, buffer: await file.arrayBuffer(), handle };
			} catch (e) { if (e.name === 'AbortError') return null; throw e; }
		}
		return new Promise((resolve) => {
			const input = $('fileInput');
			input.accept = accept.ext.join(',');
			input.onchange = async () => { const f = input.files[0]; input.value = ''; resolve(f ? { name: f.name, buffer: await f.arrayBuffer(), handle: null } : null); };
			input.click();
		});
	}
	async function saveFile(suggested, data, accept, handle, forceAs) {
		if (window.showSaveFilePicker) {
			try {
				if (!handle || forceAs) handle = await window.showSaveFilePicker({ suggestedName: suggested, types: [{ description: accept.name, accept: { 'application/octet-stream': accept.ext } }] });
				const writable = await handle.createWritable();
				await writable.write(data);
				await writable.close();
				return handle;
			} catch (e) { if (e.name === 'AbortError') return handle; throw e; }
		}
		const blob = new Blob([data], { type: 'application/octet-stream' });
		const a = document.createElement('a');
		a.href = URL.createObjectURL(blob); a.download = suggested; a.click();
		setTimeout(() => URL.revokeObjectURL(a.href), 2000);
		return null;
	}
	const TERRAIN_FILE = { name: '地形', ext: ['.terrain'] }, ROADNET_FILE = { name: '路网', ext: ['.roadnet'] };
	function resetEditing() {
		const tool = UI.tool(); if (tool && tool.cancel) tool.cancel();
		S.sel = null; S.hover = null; S.flash = null;
	}
	// 载入地形(界面"打开地形"和测试/调试都走这里)。
	UI.loadTerrain = function (buffer) {
		S.terrain = ME.readTerrain(buffer);
		S.model.mapW = S.terrain.w; S.model.mapH = S.terrain.h;
		UI.view.rebuildTerrain(); UI.clearHistory(); UI.fitView(); UI.changed();
	};
	UI.loadRoadnet = function (text) {
		const data = ME.readRoadnet(text);
		if (!data.source) throw new Error('这个.roadnet里没有source段(不是编辑器导出的)，无法继续编辑');
		const was = data.source.version;
		S.model = ME.migrateModel(data.source);
		resetEditing(); UI.clearHistory(); UI.changed();
		return was;
	};
	UI.doOpenTerrain = async function () {
		try { const f = await openFile(TERRAIN_FILE); if (!f) return; UI.loadTerrain(f.buffer); S.files.terrain = f.handle; UI.say('已打开 ' + f.name); }
		catch (e) { console.error(e); UI.say('打开地形失败：' + e.message); }
	};
	UI.doSaveTerrain = async function (as) {
		try { S.files.terrain = await saveFile('map.terrain', ME.writeTerrain(S.terrain), TERRAIN_FILE, S.files.terrain, as); UI.say('已保存地形'); }
		catch (e) { console.error(e); UI.say('保存地形失败：' + e.message); }
	};
	UI.doOpenRoadnet = async function () {
		try {
			const f = await openFile(ROADNET_FILE); if (!f) return;
			const was = UI.loadRoadnet(new TextDecoder().decode(f.buffer));
			S.files.roadnet = f.handle;
			UI.say('已打开 ' + f.name + (was < ME.MODEL_VERSION ? '(旧版文件，保存后升级成新格式)' : ''));
		} catch (e) { console.error(e); UI.say('打开路网失败：' + e.message); }
	};
	UI.doSaveRoadnet = async function (as) {
		try {
			ME.refreshGreenAdjacency(S.model);   // 绿化区每条边相邻的地块：保存时刷新进source
			const { output, warnings } = ME.exportRoadnet(S.model, S.terrain);
			S.warnings = warnings; UI.refreshWarnings();
			S.files.roadnet = await saveFile('map.roadnet', ME.writeRoadnet(S.model, output), ROADNET_FILE, S.files.roadnet, as);
			UI.say('已保存路网' + (warnings.length ? `(有${warnings.length}条警告)` : ''));
		} catch (e) { console.error(e); UI.say('保存路网失败：' + e.message); }
	};
	UI.doSaveAll = async function () { await UI.doSaveTerrain(false); await UI.doSaveRoadnet(false); };
	UI.doNew = function () {
		const w = parseInt(prompt('地图宽(element，1个=10m；游戏默认1024，必须是2的幂)', '1024'), 10);
		if (!w) return;
		const h = parseInt(prompt('地图高(element)', String(w)), 10);
		if (!h) return;
		if (w * h > 4096 * 4096) { UI.say('太大了'); return; }
		S.terrain = new ME.Terrain(w, h); S.model = ME.newModel(w, h);
		S.files = { terrain: null, roadnet: null };
		resetEditing(); ME.touch(); UI.view.rebuildTerrain(); UI.clearHistory(); UI.fitView(); UI.changed();
	};

	// ======================= 鼠标 =======================
	const DRAG_THRESHOLD_PX = 5;   // Alt+拖节点/把手：鼠标离开按下点超过这么多像素才真正开始拖(点一下的抖动不算)
	let spaceDown = false;
	// 右栏输入框的change在失焦时才触发；点画布时先让正在编辑的输入框失焦，把修改提交进模型。
	function commitFocusedInput() {
		const a = document.activeElement;
		if (a && a !== document.body && /INPUT|SELECT|TEXTAREA/.test(a.tagName)) a.blur();
	}
	UI.commitFocusedInput = commitFocusedInput;
	function eventPos(e) {
		const rect = $('center').getBoundingClientRect();
		const sx = e.clientX - rect.left, sy = e.clientY - rect.top;
		return { sx, sy, w: UI.toWorld(sx, sy), inside: sx >= 0 && sy >= 0 && sx <= rect.width && sy <= rect.height };
	}
	// 工具开始一个拖拽：{type, move(w,e), up(w,e,moved), threshold?(像素，默认0=立刻开始)}
	UI.startDrag = function (e, drag) {
		drag.cx = e.clientX; drag.cy = e.clientY; drag.started = !(drag.threshold > 0); drag.moved = false;
		S.drag = drag;
	};
	function onDown(e) {
		commitFocusedInput();
		const p = eventPos(e);
		S.mouse = p.w;
		if (e.button === 1 || e.button === 2 || (e.button === 0 && spaceDown)) {
			S.drag = { type: 'pan', rc: e.button === 2, moved: false, sx: p.sx, sy: p.sy, ox: S.view.ox, oy: S.view.oy };
			e.preventDefault(); return;
		}
		if (e.button !== 0) return;
		const tool = UI.tool();
		if (tool && tool.down) tool.down(p.w, e);
		S.dirty.over = true;
	}
	function onMove(e) {
		const p = eventPos(e);
		const d = S.drag;
		S.mouse = p.inside || d ? p.w : null;
		UI.updateStatus();
		if (d) {
			if (d.type === 'pan') {
				if (Math.hypot(p.sx - d.sx, p.sy - d.sy) > 4) d.moved = true;
				S.view.ox = d.ox + (p.sx - d.sx); S.view.oy = d.oy + (p.sy - d.sy);
				UI.viewChanged(); return;
			}
			if (!d.started) { if (Math.hypot(e.clientX - d.cx, e.clientY - d.cy) < d.threshold) return; d.started = true; }
			d.moved = true;
			if (d.move) d.move(p.w, e);
		} else {
			const tool = UI.tool();
			if (tool && tool.move && p.inside) tool.move(p.w, e);
			UI.updateAltHover(p.inside ? p.w : null, e.altKey);
		}
		S.dirty.over = true;
	}
	function onUp(e) {
		const d = S.drag;
		if (!d) return;
		S.drag = null;
		const p = eventPos(e);
		if (d.type === 'pan') {
			// 右键点一下(没拖动)：交给工具(退一步/结束绘制/删除站点...)
			if (d.rc && !d.moved) { const tool = UI.tool(); if (tool && tool.rightClick) tool.rightClick(p.w, e); }
		} else if (d.up) d.up(p.w, e, d.started && d.moved);
		UI.updateAltHover(p.inside ? p.w : null, e.altKey);
		S.dirty.over = true;
	}
	function onWheel(e) {
		e.preventDefault();
		const tool = UI.tool();
		if (tool && tool.wheel && tool.wheel(e)) return;
		const p = eventPos(e);
		zoomAt(p.sx, p.sy, e.deltaY < 0 ? 1.15 : 1 / 1.15);
	}
	function onKeyDown(e) {
		// 单独按Alt：浏览器会把焦点切到菜单栏，拦掉；同时刷新"按住Alt=在选择"的悬停高亮(不用等鼠标动)。
		if (e.key === 'Alt') { e.preventDefault(); UI.updateAltHover(S.mouse, true); return; }
		const typing = e.target && /INPUT|SELECT|TEXTAREA/.test(e.target.tagName);
		if (typing && e.key !== 'Escape') return;
		const ctrl = e.ctrlKey || e.metaKey, key = e.key.toLowerCase();
		if (e.key === ' ') { spaceDown = true; e.preventDefault(); return; }
		if (ctrl && key === 'z') { e.preventDefault(); if (e.shiftKey) UI.redo(); else UI.undo(); return; }
		if (ctrl && key === 'y') { e.preventDefault(); UI.redo(); return; }
		if (ctrl && key === 's') { e.preventDefault(); UI.doSaveAll(); return; }
		const tool = UI.tool();
		if (e.key === 'Escape') {
			if (typing) e.target.blur();
			if (tool && tool.cancel) tool.cancel();
			if (S.drag && S.drag.cancel) { S.drag.cancel(); S.drag = null; }
			S.dirty.over = true; UI.refreshPanels(); return;
		}
		if (tool && tool.key && tool.key(e)) { e.preventDefault(); S.dirty.over = true; return; }
		if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); UI.deleteSelection(); return; }
		// 数字键1~6切模式
		if (!ctrl && !e.altKey && /^[1-6]$/.test(e.key)) UI.setTool(UI.TOOL_ORDER[parseInt(e.key, 10) - 1][0]);
	}

	// ======================= 状态栏 =======================
	UI.updateStatus = function () {
		const m = S.mouse, T = S.terrain;
		let text = '';
		if (m) {
			text = `(${m[0].toFixed(2)}, ${m[1].toFixed(2)})`;
			const x = Math.floor(m[0]), y = Math.floor(m[1]);
			if (T.inside(x, y)) {
				const i = y * T.w + x;
				// 高度=鼠标所在位置的插值高度(和导出/路面判断用的sampleHeight同一套)，不是所在格点的高度。
				text += `  地形 ${T.nameAt(i)}  高度 ${T.sampleHeight(m[0], m[1]).toFixed(2)}` + (isNaN(T.water[i]) ? '' : `  水位 ${T.water[i].toFixed(2)}`);
			}
		}
		$('statusText').textContent = text;
	};

	// ======================= 主循环 & 启动 =======================
	function frame(now) {
		if (S.mode3d) UI.view3d.render();
		else UI.view.frame(now);
		requestAnimationFrame(frame);
	}
	UI.start = function () {
		const center = $('center');
		center.addEventListener('contextmenu', (e) => e.preventDefault());
		center.addEventListener('mousedown', (e) => { if (!S.mode3d) onDown(e); });
		window.addEventListener('mousemove', (e) => { if (!S.mode3d) onMove(e); });
		window.addEventListener('mouseup', (e) => { if (!S.mode3d) onUp(e); });
		center.addEventListener('wheel', (e) => { if (!S.mode3d) onWheel(e); }, { passive: false });
		center.addEventListener('dblclick', (e) => { if (S.mode3d) return; const tool = UI.tool(); if (tool && tool.dbl) tool.dbl(eventPos(e).w, e); });
		center.addEventListener('mouseleave', () => { if (!S.drag) { S.mouse = null; S.hover = null; S.dirty.over = true; UI.updateStatus(); } });
		window.addEventListener('keydown', onKeyDown);
		window.addEventListener('keyup', (e) => { if (e.key === ' ') spaceDown = false; if (e.key === 'Alt') { e.preventDefault(); UI.updateAltHover(S.mouse, false); } });
		window.addEventListener('blur', () => { spaceDown = false; UI.updateAltHover(null, false); });
		window.addEventListener('resize', () => { UI.view.resize(); UI.view3d.resize(); });
		window.addEventListener('beforeunload', (e) => { if (hist.undo.length) { e.preventDefault(); e.returnValue = ''; } });
		UI.initPanels();
		UI.view.init();
		UI.view.rebuildTerrain();
		UI.fitView();
		UI.setTool('select');
		UI.updateStatus();
		window.addEventListener('load', () => { UI.view.resize(); UI.fitView(); });
		requestAnimationFrame(frame);
	};
})();
