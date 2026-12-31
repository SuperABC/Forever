// 地块模式：建地块(点沿路边的两个端点 → 拉进深)、Alt 拖把手调整矩形、选中地块改类型/深度/缩进/登记在哪段路名下、园区/建筑预设。
// 沿路边的两个端点可以落在节点上，也可以落在路的中间(地块的一条边只占一条路的一部分)。
// 建好/调整之后，四条边各自沿着哪些路是自动检测的(core/lots.js 的 describeLot)，右栏逐边列出。
// 地块的规则(边界路、足迹抹平、预设放置模拟器)都在 core/lots.js。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, D = UI.D, V = UI.view;
	const O = { area: 'AREA_RESIDENCE_HIGH' };
	const tool = UI.tools.lot = { pending: null, preset: null };   // pending={a,b?}(节点id)；preset={lotId, step:1|2|3, dir, sub, a, b}
	const lotOf = (id) => S.model.lots.find((l) => l.id === id);

	function areaLabel(a) {
		const kinds = { RESIDENCE: '住宅', COMMERCE: '商业', INDUSTRY: '工业', OFFICE: '办公', TEST: '测试', PLACEHOLDER: '占位(只放预设)' }, lv = { HIGH: '高', MIDDLE: '中', LOW: '低' };
		const p = a.replace('AREA_', '').split('_');
		return (kinds[p[0]] || p[0]) + (p[1] ? lv[p[1]] + '密度' : '');
	}
	const areaOptions = () => ME.AREAS.map((a) => [a, areaLabel(a)]);

	// ---- 建地块 ----
	const ALONG_STEP = 0.5;   // 落在路中间时，沿路位置按这个步长取整(从路的起点量，element；0.5=5m)，地块的尺寸才是整数
	// 鼠标处的基准点：节点优先，其次路中间的点。返回 {ref, x, y, kind:'node'|'road'}，都没有返回null。
	function anchorAt(w) {
		const m = S.model;
		const n = ME.pickNode(m, w[0], w[1], UI.pickR(10));
		if (n) return { ref: n.id, x: n.x, y: n.y, kind: 'node' };
		const hit = ME.pickRoad(m, w[0], w[1], UI.pickR(10));
		if (!hit) return null;
		const len = ME.roadLength(m, hit.road);
		let t = hit.t;
		if (!hit.road.ctrl && len > 2 * ALONG_STEP) { const sAlong = Math.round(t * len / ALONG_STEP) * ALONG_STEP; t = Math.max(ALONG_STEP, Math.min(len - ALONG_STEP, sAlong)) / len; }
		const p = ME.evalQuad(ME.quadOf(m, hit.road), t);
		return { ref: { road: hit.road.id, t }, x: p[0], y: p[1], kind: 'road' };
	}
	// 鼠标位置决定进深(带符号，沿 a→b 的左法线为正)。吸附：两条侧边线上的节点、和沿路边平行的直路(对边正好落在它的中心线上)、
	// 别的地块的角点；都不沾就按0.5取整。返回 {depth, kind:'node'|'road'|'lot'|'free'}，太浅返回null。
	function depthAt(aRef, bRef, w, excludeLotId) {
		const m = S.model, A = ME.lotAnchor(m, aRef), B = ME.lotAnchor(m, bRef);
		if (!A || !B) return null;
		const len = Math.hypot(B.x - A.x, B.y - A.y);
		if (len < 1e-6) return null;
		const ux = (B.x - A.x) / len, uy = (B.y - A.y) / len, nx = -uy, ny = ux;
		const along = (x, y) => (x - A.x) * ux + (y - A.y) * uy, off = (x, y) => (x - A.x) * nx + (y - A.y) * ny;
		const raw = off(w[0], w[1]), tol = UI.pickR(8);
		let best = null;
		const consider = (d, kind) => { const e = Math.abs(d - raw); if (Math.abs(d) >= 0.5 && e < tol && (!best || e < best.e)) best = { depth: d, kind, e }; };
		for (const n of m.nodes) {
			const al = along(n.x, n.y);
			if (Math.abs(al) < 0.4 || Math.abs(al - len) < 0.4) consider(off(n.x, n.y), 'node');
		}
		for (const r of m.roads) {
			if (r.ctrl) continue;
			const p = ME.nodeOf(m, r.a), q = ME.nodeOf(m, r.b);
			if (!p || !q) continue;
			const dp = off(p.x, p.y), dq = off(q.x, q.y), rl = Math.hypot(q.x - p.x, q.y - p.y);
			if (rl < 1e-6 || Math.abs(dq - dp) / rl * len > 0.02) continue;   // 不平行(对边两端落不到同一条线上)
			const s0 = along(p.x, p.y), s1 = along(q.x, q.y);
			if (Math.max(s0, s1) < 0.06 || Math.min(s0, s1) > len - 0.06) continue;
			consider((dp + dq) / 2, 'road');
		}
		for (const lot of m.lots) {
			if (lot.id === excludeLotId) continue;
			const cs = ME.lotCorners(m, lot);
			if (!cs) continue;
			for (const c of cs) { const al = along(c[0], c[1]); if (al > -0.4 && al < len + 0.4) consider(off(c[0], c[1]), 'lot'); }
		}
		if (best) return { depth: best.depth, kind: best.kind };
		const d = Math.round(raw * 2) / 2;
		return Math.abs(d) < 0.5 ? null : { depth: d, kind: 'free' };
	}
	const SNAP_TEXT = { node: '对齐节点', road: '对齐道路', lot: '对齐地块角点' };
	function lotPreview(m) {
		const p = tool.pending;
		if (!p || p.a === undefined || p.b === undefined || !m) return null;
		const dp = depthAt(p.a, p.b, m, -1);
		return dp ? { id: -1, a: p.a, b: p.b, depth: dp.depth, area: O.area, margin: [null, null, null, null], snap: dp.kind } : null;
	}
	// 模型改动 + 把地块足迹抹平到路的高度，合成一步撤销。
	function withFlatten(before, lot) {
		ME.touch();
		const flatten = UI.flattenLotAction(lot);
		UI.pushAction(flatten ? { kind: 'multi', list: [{ kind: 'm', before }, flatten] } : { kind: 'm', before });
		return flatten;
	}
	// 自动检测的结果：哪几条边临街。
	function frontageText(lotId) {
		const li = D.lotInfo(lotId), names = li ? li.info.directions.filter((d) => d.road).map((d) => d.name) : [];
		return names.length ? `${names.join('、')}边临街` : '没有检测到沿着路的边';
	}
	function lotClick(w) {
		const p = tool.pending, an = !p || p.b === undefined ? anchorAt(w) : null;
		if (!p) { if (an) tool.pending = { a: an.ref }; else UI.say('先点一个路口/节点，或者点在路上，作为地块沿路边的一端'); return; }
		if (p.b === undefined) {
			if (!an || ME.sameLotRef(an.ref, p.a)) { UI.say('再点这条边的另一端(节点或路上的一点；可以隔着中间的节点，只要沿直线连着路)'); return; }
			// 强制规则：两点之间必须整条沿着直线的平地路/地形贴合路面的路(一条路或它的一部分，或首尾相连的几条)，否则不能建(占位分区除外)。
			const chk = O.area === 'AREA_PLACEHOLDER' ? {} : ME.lotBaseRoadCheck(S.model, S.terrain, p.a, an.ref);
			if (chk.error) { UI.say(chk.error); return; }
			p.b = an.ref; return;
		}
		const lot = lotPreview(w);
		if (!lot) { UI.say('把鼠标拉开一点决定进深'); return; }
		tool.pending = null;
		const before = UI.snapshot();
		const created = ME.addLot(S.model, lot.a, lot.b, lot.depth, O.area);
		const flatten = withFlatten(before, created);
		UI.select({ kind: 'lot', id: created.id });
		UI.say(`已建地块：${frontageText(created.id)}` + (flatten ? `；下面 ${flatten.indices.length} 个格子已抹平到高度 ${ME.lotZ(S.model, created).toFixed(3)}` : ''));
	}

	// ---- 调整矩形：选中地块后按住 Alt 拖把手。沿路边的两端(圆点)=换基准点；对边中点(方块)=改进深。 ----
	function handlesOf(lot) {
		const cs = ME.lotCorners(S.model, lot);
		return cs ? { a: [cs[0][0], cs[0][1]], b: [cs[1][0], cs[1][1]], depth: [(cs[2][0] + cs[3][0]) / 2, (cs[2][1] + cs[3][1]) / 2] } : null;
	}
	function handleAt(lot, w) {
		const h = handlesOf(lot);
		if (!h) return null;
		let best = null, bd = UI.pickR(10);
		for (const key of ['a', 'b', 'depth']) { const d = Math.hypot(h[key][0] - w[0], h[key][1] - w[1]); if (d <= bd) { bd = d; best = key; } }
		return best;
	}
	function startHandleDrag(e, lot, which) {
		const before = UI.snapshot(), id = lot.id;
		// 拖基准点时地块留在路的同一侧：记下原来的朝向(从沿路边指向地块里面)。
		const c0 = ME.lotCorners(S.model, lot), inward = [c0[3][0] - c0[0][0], c0[3][1] - c0[0][1]];
		UI.startDrag(e, {
			type: 'lothandle', threshold: 5, which, mark: null, bad: '',
			move(w) {
				const q = lotOf(id); if (!q) return;
				if (which === 'depth') {
					const dp = depthAt(q.a, q.b, w, id);
					if (dp) { q.depth = dp.depth; const h = handlesOf(q); this.mark = h && { p: h.depth, kind: dp.kind }; }
				} else {
					const an = anchorAt(w);
					if (an && !ME.sameLotRef(an.ref, which === 'a' ? q.b : q.a)) {
						q[which] = an.ref;
						const A = ME.lotAnchor(S.model, q.a), B = ME.lotAnchor(S.model, q.b);
						if (A && B && (-(B.y - A.y) * inward[0] + (B.x - A.x) * inward[1]) * q.depth < 0) q.depth = -q.depth;
						this.mark = { p: [an.x, an.y], kind: an.kind };
					}
					const chk = q.area === 'AREA_PLACEHOLDER' ? {} : ME.lotBaseRoadCheck(S.model, S.terrain, q.a, q.b);
					this.bad = chk.error || '';
				}
				UI.changed(false);
			},
			up(w, ev, moved) {
				if (!moved) return;
				const q = lotOf(id);
				if (!q || !ME.lotCorners(S.model, q)) { UI.commitDrag(before, false); return; }
				if (this.bad) { UI.commitDrag(before, false); UI.say('已放回原处：' + this.bad); return; }
				const was = before.lots.find((l) => l.id === id);
				if (was && JSON.stringify([was.a, was.b, was.depth]) === JSON.stringify([q.a, q.b, q.depth])) { UI.commitDrag(before, false); return; }   // 拖了一圈没变：不进撤销栈
				// 调整后足迹变了：和建地块一样把新足迹抹平(合成一步撤销)。
				withFlatten(before, q);
				UI.say('已调整地块：' + frontageText(id));
			},
			cancel() { UI.commitDrag(before, false); },
		});
	}

	// ---- 预设 ----
	// 选中地块 → "添加预设" → 点3次：沿路段起点、沿路段终点(都在一条有路的边上)、进深。吸附和放置校验用 core/lots.js 里和Core一一对应的模拟器。
	function startPreset(lot) {
		if (!D.replays().get(lot.id)) { UI.say('这块地的缩进把它吃光了，不能加预设'); return; }
		tool.pending = null; tool.preset = { lotId: lot.id, step: 1 };
		UI.refreshPanels(true); UI.redraw();
		UI.say('点沿路段的起点(必须靠近这块地有路的边)，Esc/右键取消');
	}
	const along = (d, lx, ly) => (d.dir <= 1 ? ly : lx);
	const edgePoint = (sub, dir, v) => (dir === 0 ? [sub.x0, v] : dir === 1 ? [sub.x1, v] : dir === 2 ? [v, sub.y0] : [v, sub.y1]);
	// 鼠标当前位置对应的预设预览：{rep, sub, dir, a, b, depth, rect, placed, mark, hint, bad}，点击和绘制共用。
	function presetPreview(w) {
		const d = tool.preset; if (!d) return null;
		const rep = D.replays().get(d.lotId); if (!rep) return null;
		const [lx, ly] = ME.worldToLocal(rep.frame, w[0], w[1]);
		if (d.step === 1) {
			const idx = ME.poolIndexAt(rep.pool, lx, ly);
			if (idx < 0) return { rep, hint: '点在这块地的空闲区域里(小路和已有预设上不行)', bad: true };
			const sub = rep.pool[idx];
			const dist = [Math.abs(lx - sub.x0), Math.abs(lx - sub.x1), Math.abs(ly - sub.y0), Math.abs(ly - sub.y1)];
			let dir = 0; for (let k = 1; k < 4; k++) if (dist[k] < dist[dir]) dir = k;
			if (!sub.road[dir]) return { rep, sub, dir, hint: `${ME.DIRECTION_NAMES[dir]}边没有路，不能用来放预设`, bad: true };
			const span = ME.edgeSpan(sub, dir), a = ME.snapValue(dir <= 1 ? ly : lx, span.lo, span.hi);
			return { rep, sub, dir, a, mark: { p: edgePoint(sub, dir, a), snapped: a === span.lo || a === span.hi }, hint: `${ME.DIRECTION_NAMES[dir]}边临街：点沿路段的起点` };
		}
		const span = ME.edgeSpan(d.sub, d.dir), b = ME.snapValue(along(d, lx, ly), span.lo, span.hi);
		if (d.step === 2) return { rep, sub: d.sub, dir: d.dir, a: d.a, b, mark: { p: edgePoint(d.sub, d.dir, b), snapped: b === span.lo || b === span.hi }, hint: '点沿路段的终点' };
		const v = d.dir === 0 ? lx - d.sub.x0 : d.dir === 1 ? d.sub.x1 - lx : d.dir === 2 ? ly - d.sub.y0 : d.sub.y1 - ly;
		const depth = ME.snapDepth(v, span.depthMax), lo = Math.min(d.a, d.b), hi = Math.max(d.a, d.b);
		// 进深点：落在进深线上，沿路方向取鼠标位置夹在[lo,hi]内；吸附=进深吃满子块(对边)。
		const am = Math.max(lo, Math.min(hi, along(d, lx, ly)));
		const dEdge = d.dir === 0 ? [d.sub.x0 + depth, am] : d.dir === 1 ? [d.sub.x1 - depth, am] : d.dir === 2 ? [am, d.sub.y0 + depth] : [am, d.sub.y1 - depth];
		const mark = { p: dEdge, snapped: depth === span.depthMax };
		if (depth < ME.PRESET.MIN_LOT_EXTENT) return { rep, sub: d.sub, dir: d.dir, a: lo, b: hi, depth, mark, hint: '进深至少' + ME.PRESET.MIN_LOT_EXTENT, bad: true };
		const rect = ME.rectFromEdge(d.sub, d.dir, lo, hi, depth), res = ME.placePresetRect(rep.pool, rect, d.dir);
		return { rep, sub: d.sub, dir: d.dir, a: lo, b: hi, depth, mark, rect, placed: res.placed || null, hint: res.error ? res.error : `进深 ${depth}：点击确定`, bad: !!res.error };
	}
	function presetClick(w) {
		const d = tool.preset, pv = presetPreview(w);
		if (!pv) { tool.preset = null; UI.refreshPanels(true); return; }
		if (pv.bad) { UI.say(pv.hint); return; }
		if (d.step === 1) { Object.assign(d, { step: 2, dir: pv.dir, sub: pv.sub, a: pv.a }); UI.say('点沿路段的终点'); UI.refreshPanels(true); return; }
		if (d.step === 2) {
			if (Math.abs(pv.b - d.a) < ME.PRESET.MIN_LOT_EXTENT) { UI.say(`沿路段至少 ${ME.PRESET.MIN_LOT_EXTENT} 长`); return; }
			d.b = pv.b; d.step = 3; UI.say('移动鼠标决定进深，再点一下确定'); UI.refreshPanels(true); return;
		}
		const rect = pv.rect, dir = d.dir, lotId = d.lotId;
		tool.preset = null;
		const res = UI.modelOp((m) => ({ preset: ME.addPreset(m, m.lots.find((l) => l.id === lotId), dir, rect) }));
		if (res.preset) UI.select({ kind: 'preset', id: res.preset.id, lotId });
		UI.say('预设已建，在右边填写要放的园区/建筑 id');
	}

	// ---- Alt：选中地块的把手 > 已放置的预设 > 地块 ----
	const selectedLot = () => (S.sel && S.sel.kind === 'lot' ? lotOf(S.sel.id) : null);
	// 按住Alt点这里会选中什么(悬停高亮和点击共用)。
	tool.altPick = function (w) {
		const cur = selectedLot();
		if (cur && handleAt(cur, w)) return { kind: 'lot', id: cur.id };
		for (const lot of S.model.lots) {
			if (!lot.presets || !lot.presets.length) continue;
			const rep = D.replays().get(lot.id); if (!rep) continue;
			const [lx, ly] = ME.worldToLocal(rep.frame, w[0], w[1]);
			for (let i = lot.presets.length - 1; i >= 0; i--) {
				const pl = rep.steps[i].placed || lot.presets[i];
				if (lx >= pl.x0 && lx <= pl.x1 && ly >= pl.y0 && ly <= pl.y1) return { kind: 'preset', id: lot.presets[i].id, lotId: lot.id };
			}
		}
		for (const li of D.lots()) if (ME.pointInRing(w[0], w[1], li.inner || li.info.corners)) return { kind: 'lot', id: li.lot.id };   // 按缩进后的矩形(画出来的那一块)
		return null;
	};
	function altDown(w, e) {
		const cur = selectedLot(), h = cur ? handleAt(cur, w) : null;
		if (h) { startHandleDrag(e, cur, h); return; }
		UI.select(tool.altPick(w));
	}

	tool.stateKey = () => JSON.stringify([O, tool.preset && [tool.preset.lotId, tool.preset.step]]);
	tool.down = function (w, e) {
		if (e.altKey) { altDown(w, e); return; }
		if (tool.preset) presetClick(w); else lotClick(w);
	};
	tool.rightClick = function () {
		if (tool.preset) { tool.preset = null; UI.refreshPanels(true); return true; }
		if (tool.pending) { tool.pending = null; return true; }
		return false;
	};
	tool.cancel = function () { tool.pending = null; if (tool.preset) { tool.preset = null; UI.refreshPanels(true); } };
	tool.drawing = () => !!tool.pending || !!tool.preset;

	const MARK_COLORS = { node: '#4cff9e', road: '#4cc9ff', lot: '#ffb347', free: '#aaaaaa' };
	function drawHandles(g, lot, active) {
		const h = handlesOf(lot);
		if (!h) return;
		g.setLineDash([]); g.lineWidth = 1.5; g.strokeStyle = '#111';
		for (const key of ['a', 'b']) { const [sx, sy] = UI.toScreen(h[key][0], h[key][1]); g.fillStyle = active === key ? '#ffd24c' : '#fff'; g.beginPath(); g.arc(sx, sy, 5.5, 0, Math.PI * 2); g.fill(); g.stroke(); }
		const [dx, dy] = UI.toScreen(h.depth[0], h.depth[1]);
		g.fillStyle = active === 'depth' ? '#ffd24c' : '#fff'; g.beginPath(); g.rect(dx - 5, dy - 5, 10, 10); g.fill(); g.stroke();
	}
	tool.overlay = function (g, m, picking) {
		const d = S.drag, cur = selectedLot();
		if (cur && !tool.preset) drawHandles(g, cur, d && d.type === 'lothandle' ? d.which : null);
		if (d && d.type === 'lothandle') {
			if (d.mark) V.ring(g, d.mark.p[0], d.mark.p[1], 9, d.bad ? '#ff4d4d' : MARK_COLORS[d.mark.kind], 2.5);
			const q = lotOf(cur ? cur.id : -1), h = q && handlesOf(q);
			if (h) {
				const [sx, sy] = UI.toScreen(h.depth[0], h.depth[1]);
				V.label(g, d.bad ? '放在这里不行：沿路边没有整条落在路上' : `进深 ${(Math.abs(q.depth) * 10).toFixed(0)}m` + (d.which === 'depth' && d.mark && SNAP_TEXT[d.mark.kind] ? `(${SNAP_TEXT[d.mark.kind]})` : ''), sx + 14, sy - 10, d.bad ? '#ffb3b3' : '#9ff0b4', 'left', 12);
			}
			return;
		}
		if (!m) return;
		if (tool.preset) { presetOverlay(g, m); return; }
		const p = tool.pending;
		if (p && p.b !== undefined) {
			const lot = lotPreview(m), corners = lot && ME.lotCorners(S.model, lot);
			if (corners) {
				V.poly(g, corners, true); g.fillStyle = V.areaColor(O.area) + '55'; g.fill(); g.setLineDash([6, 4]); g.strokeStyle = '#fff'; g.lineWidth = 2; g.stroke(); g.setLineDash([]);
				const [sx, sy] = UI.toScreen(m[0], m[1]);
				V.label(g, `进深 ${(Math.abs(lot.depth) * 10).toFixed(0)}m` + (SNAP_TEXT[lot.snap] ? `(${SNAP_TEXT[lot.snap]})` : ''), sx + 14, sy - 10, '#9ff0b4', 'left', 12);
			}
			return;
		}
		// 还在选沿路边的两端：鼠标下的落点(绿圈=节点，蓝圈=路上的点)；已有第一个点时连一条虚线，标出这一段行不行、有多长。
		const an = anchorAt(m);
		if (p) {
			const a = ME.lotAnchor(S.model, p.a);
			if (a) {
				const end = an ? [an.x, an.y] : m;
				const chk = an && !ME.sameLotRef(an.ref, p.a) && O.area !== 'AREA_PLACEHOLDER' ? ME.lotBaseRoadCheck(S.model, S.terrain, p.a, an.ref) : {};
				g.setLineDash([6, 4]); g.strokeStyle = chk.error ? '#ff4d4d' : '#fff'; g.lineWidth = 1.5; V.poly(g, [[a.x, a.y], end]); g.stroke(); g.setLineDash([]);
				V.ring(g, a.x, a.y, 7, '#ffd24c', 2);
				if (an) { const [sx, sy] = UI.toScreen(m[0], m[1]); V.label(g, chk.error ? '这一段没有整条沿着路' : `${(Math.hypot(end[0] - a.x, end[1] - a.y) * 10).toFixed(0)}m`, sx + 14, sy - 10, chk.error ? '#ffb3b3' : '#9ff0b4', 'left', 12); }
			}
		}
		if (an) V.ring(g, an.x, an.y, 8, MARK_COLORS[an.kind], 2);
	};
	// 预设绘制中的预览：自由地块轮廓、悬停的边、已定的沿路段、进深矩形、吸附标记。
	function presetOverlay(g, m) {
		const d = tool.preset, rep = D.replays().get(d.lotId);
		if (!rep) return;
		g.setLineDash([5, 4]); g.strokeStyle = '#4cc9ff'; g.lineWidth = 1.5;
		for (const sub of rep.pool) { V.poly(g, V.quadWorld(rep.frame, sub), true); g.stroke(); }
		g.setLineDash([]);
		const pv = presetPreview(m);
		if (!pv) return;
		const edgePts = (sub, dir, a, b) => (dir === 0 ? [[sub.x0, a], [sub.x0, b]] : dir === 1 ? [[sub.x1, a], [sub.x1, b]] : dir === 2 ? [[a, sub.y0], [b, sub.y0]] : [[a, sub.y1], [b, sub.y1]]);
		const worldLine = (pts, col, wd) => { V.poly(g, pts.map((q) => ME.localToWorld(rep.frame, q[0], q[1]))); g.strokeStyle = col; g.lineWidth = wd; g.stroke(); };
		if (d.step === 1 && pv.sub && pv.dir !== undefined) { const span = ME.edgeSpan(pv.sub, pv.dir); worldLine(edgePts(pv.sub, pv.dir, span.lo, span.hi), pv.bad ? '#ff4d4d' : '#4cff9e', 4); }
		if (d.step >= 2 && pv.a !== undefined && pv.b !== undefined) worldLine(edgePts(pv.sub, pv.dir, Math.min(pv.a, pv.b), Math.max(pv.a, pv.b)), '#4cff9e', 4);
		if (d.step === 3 && pv.rect) {
			V.poly(g, V.quadWorld(rep.frame, pv.placed || pv.rect), true);
			g.fillStyle = (pv.bad ? '#ff4d4d' : '#4cff9e') + '55'; g.fill(); g.setLineDash([6, 4]); g.strokeStyle = pv.bad ? '#ff4d4d' : '#fff'; g.lineWidth = 2; g.stroke(); g.setLineDash([]);
		}
		if (pv.mark) {
			// 落点小圆圈：橙色大圈=吸附到了角/端点/对边，白色小圈=边上的普通位置(按0.5取整)；红=这次点击会被拒绝。
			const [wx, wy] = ME.localToWorld(rep.frame, pv.mark.p[0], pv.mark.p[1]), [sx, sy] = UI.toScreen(wx, wy);
			const col = pv.bad ? '#ff4d4d' : pv.mark.snapped ? '#ff9f1a' : '#ffffff';
			g.beginPath(); g.arc(sx, sy, pv.mark.snapped ? 8 : 6, 0, Math.PI * 2); g.fillStyle = col + '55'; g.fill(); g.lineWidth = 2.5; g.strokeStyle = col; g.stroke();
			g.beginPath(); g.arc(sx, sy, 1.8, 0, Math.PI * 2); g.fillStyle = col; g.fill();
			if (pv.mark.snapped) V.label(g, '吸附', sx + 11, sy + 15, '#ffd08a');
		}
		if (pv.hint) { const [sx, sy] = UI.toScreen(m[0], m[1]); V.label(g, pv.hint, sx + 14, sy - 10, pv.bad ? '#ff9a9a' : '#fff', 'left', 12); }
	}

	// ---- 面板 ----
	tool.left = function (box) {
		box.append(UI.tips('lot', [
			'建地块：点沿路边的一端 → 点另一端 → 移动鼠标拉出进深再点一下。',
			'两端可以点在节点上(绿圈)，也可以点在路的中间(蓝圈，沿路按 5m 取整)：地块的一条边可以只占一条路的一部分，也可以跨沿直线首尾相连的几段路。',
			'沿路边必须整条落在直线的"平地"或"地形贴合路面"路上，而且等高。进深会吸到对齐的节点、平行的路、别的地块的角点。',
			'四条边各自临不临街是自动检测的(建好/调整后右栏逐边列出)：一条边整条落在路上就算，路比边长也可以。',
			'调整：按住 Alt 点选地块，再按住 Alt 拖两个圆点(沿路边的两端)或方块(进深)。松手后重新检测并抹平。',
			'建好后地块下面的地形自动抹平到路的高度并锁定，笔刷改不了。占位分区不受这些限制。',
			'按住 Alt 点 = 选地块/预设。右键/Esc 取消正在画的。',
		]));
		box.append(UI.h('新建地块'));
		box.append(UI.row('类型', UI.sel(areaOptions(), O.area, (v) => { O.area = v; UI.redraw(); })));
		box.append(UI.el('div', { class: 'chips' }, ...ME.AREAS.map((a) => UI.el('span', { class: 'chip' + (O.area === a ? ' on' : ''), title: areaLabel(a), onclick: () => { O.area = a; UI.refreshPanels(true); } }, UI.swatch(V.areaColor(a))))));
	};
	tool.right = function (box) {
		const m = S.model, sel = S.sel;
		box.append(UI.h('选中'));
		if (!sel || !UI.selExists(sel)) { box.append(UI.hint('无。按住 Alt 点地块或预设。')); return; }
		if (sel.kind === 'preset') { presetPanel(box, sel); return; }
		if (sel.kind !== 'lot') return;
		const lot = lotOf(sel.id), li = D.lotInfo(lot.id);
		const refText = (ref) => (ME.isLotRoadRef(ref) ? (() => { const r = ME.roadOf(m, ref.road); return (r && r.name ? r.name : '路' + ref.road) + '上'; })() : '节点' + ref);
		box.append(UI.el('div', null, `地块 ${lot.id}` + (li ? `  高度 ${li.info.corners[0][2].toFixed(2)}` : '')));
		box.append(UI.hint(`沿路边：${refText(lot.a)} → ${refText(lot.b)}` + (li ? `，长 ${(Math.hypot(li.info.corners[1][0] - li.info.corners[0][0], li.info.corners[1][1] - li.info.corners[0][1]) * 10).toFixed(0)}m` : '') + '。按住 Alt 拖圆点/方块可以调整。'));
		box.append(UI.row('类型', UI.sel(areaOptions(), lot.area, (v) => UI.modelOp(() => { lotOf(lot.id).area = v; }))));
		box.append(UI.row('进深', UI.num(lot.depth.toFixed(2), (v) => {
			if (!v) return;
			// 改进深会让地块盖到新的格子：和建地块一样把新足迹抹平(合成一步撤销)。
			const before = UI.snapshot();
			lotOf(lot.id).depth = v;
			withFlatten(before, lotOf(lot.id));
		}, { step: 0.5 })));
		if (li) {
			box.append(UI.h('四条边：缩进 / 沿着的路(自动检测)'));
			li.info.directions.forEach((d, i) => {
				const input = UI.el('input', { type: 'number', step: 0.1, placeholder: d.auto.toFixed(2), value: d.custom === null ? '' : d.custom, title: '缩进(留空=自动，取这条边上最宽那条路的半宽)' });
				input.addEventListener('change', () => UI.modelOp(() => { lotOf(lot.id).margin[i] = input.value === '' ? null : parseFloat(input.value); }));
				const roadName = (r) => r.name || ('路' + r.id);
				let road;
				if (!d.roads.length) road = UI.el('span', { class: 'hint' }, '无路');
				else if (d.roads.length === 1) road = UI.el('span', { class: 'hint', title: '点击选中这条路', style: 'cursor:pointer', onclick: () => UI.jumpTo([{ kind: 'road', id: d.road.id }]) }, roadName(d.road));
				else {
					// 这条边跨了几段路：游戏里只能登记一段，选哪一段(默认最长的)。
					road = UI.sel(d.roads.map((r) => [r.id, roadName(r) + `(${(ME.roadLength(m, r) * 10).toFixed(0)}m)`]), d.road.id, (v) => UI.modelOp(() => {
						const q = lotOf(lot.id); if (!q.frontRoad) q.frontRoad = [null, null, null, null]; q.frontRoad[i] = parseInt(v, 10);
					}), { title: `这条边跨了 ${d.roads.length} 段路；游戏里地块的每条边只能登记一段，选登记在哪一段名下` });
				}
				box.append(UI.row(d.name, input, road));
			});
		}
		box.append(UI.h(`园区/建筑预设(${(lot.presets || []).length})`));
		if (tool.preset && tool.preset.lotId === lot.id) box.append(UI.hint(['', '点沿路段起点(靠近有路的边)', '点沿路段终点', '移动鼠标定进深，点击确定'][tool.preset.step] + '；Esc/右键取消'), UI.btn('取消添加', () => tool.cancel()));
		else box.append(UI.btn('＋添加预设', () => startPreset(lot)));
		for (const p of lot.presets || []) {
			box.append(UI.item([UI.swatch(V.presetColor(p.modId)), UI.el('span', { class: 'grow' }, p.name ? `${p.name}  ` : '', p.modId || '(未填id)'), UI.el('span', { class: 'dim' }, '预设' + p.id)], () => UI.select({ kind: 'preset', id: p.id, lotId: lot.id })));
		}
		box.append(UI.btn('删除地块', UI.deleteSelection));
	};
	function presetPanel(box, sel) {
		const hit = UI.findPreset(sel.id), p = hit.preset, lot = hit.lot, rep = D.replays().get(lot.id);
		const step = rep && rep.steps[lot.presets.indexOf(p)], pl = step && step.placed ? step.placed : p;
		const edit = (fn) => UI.modelOp(() => { fn(UI.findPreset(p.id).preset); });
		box.append(UI.el('div', null, `预设 ${p.id}(地块 ${lot.id})`));
		box.append(UI.row('id', UI.text(p.modId || '', (v) => edit((q) => { q.modId = v; }), { placeholder: 'zone_xxx 或 building_xxx' })));
		box.append(UI.hint('id 以 zone_ 开头=园区，否则=建筑；游戏里该 mod 必须已启用。留空=按地块分区权重随机放一栋。'));
		box.append(UI.row('名字', UI.text(p.name || '', (v) => edit((q) => { if (v) q.name = v; else delete q.name; }), { placeholder: '给玩家看的名字(车站名)，可空' })));
		box.append(UI.row('临街', UI.el('span', null, ME.DIRECTION_NAMES[p.dir] + '边')));
		box.append(UI.row('尺寸', UI.el('span', null, `${((pl.x1 - pl.x0) * 10).toFixed(0)}m × ${((pl.y1 - pl.y0) * 10).toFixed(0)}m`)));
		if (step && step.error) box.append(UI.el('div', { class: 'warn' }, '无效：' + step.error));
		const uses = D.stationUses().get(p.id);
		if (uses) {
			box.append(UI.h('被这些线路环用作车站'));
			for (const u of uses) box.append(UI.item([UI.swatch(ME.routeColor(u.loop.routeId)), UI.el('span', { class: 'grow' }, u.loop.name || ('环' + u.loop.id)), UI.el('span', { class: 'dim' }, `第${u.index + 1}项`)], () => UI.jumpTo([{ kind: 'tloop', id: u.loop.id, index: u.index }])));
		}
		box.append(UI.tabs(UI.btn('返回地块', () => UI.select({ kind: 'lot', id: lot.id })), UI.btn('删除预设', UI.deleteSelection)));
	}
})();
