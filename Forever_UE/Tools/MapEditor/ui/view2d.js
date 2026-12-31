// 2D 视图：三层画布叠在一起，各自按需重画。
//   底图层 cBase ：地形色块 + 等高线 + 网格。地形或视图变了才重画。
//   要素层 cScene：绿化 / 地块(含预设) / 路 / 线路 / 节点 / 线路环 / 公交。模型变了才重画；按高度从低到高画(隧道在下、桥在上)。
//   覆盖层 cOver ：所有文字标注(节点高度、预设名、站名、环的序号)、选中高亮、悬停高亮、工具的鼠标预览、框选框、闪烁提示。鼠标每动一下只重画这一层。
//                  文字不画进要素层：要素层在平移/缩放时可能被整张拉伸着顶一会儿，画进去的字会跟着变大变小。
// 平移/缩放时：GPU模式要素层直接重画(有视口裁剪和几何缓存，很快)；CPU渲染模式先把旧图用CSS变换顶着，停下来再光栅化一次。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, D = UI.D, $ = UI.$, clamp = UI.clamp;
	const V = UI.view = {};
	const toScreen = UI.toScreen, toWorld = UI.toWorld;

	const ROAD_COLORS = V.ROAD_COLORS = { ground: '#4a4f58', hug: '#6f8f5a', fit: '#5a8f8f', mouth: '#7a4b9a', tunnel: '#b46ae0', bridge: '#e0962f' };
	// 地块类型颜色：住宅=绿，商业=蓝，工业=黄/棕，办公=粉/紫(都是 低/中/高)，测试=红，占位=灰。必须是6位hex(后面会拼透明度后缀)。
	const AREA_COLORS = {
		AREA_RESIDENCE_LOW: '#86efac', AREA_RESIDENCE_MIDDLE: '#16a34a', AREA_RESIDENCE_HIGH: '#14532d',
		AREA_COMMERCE_LOW: '#7dd3fc', AREA_COMMERCE_MIDDLE: '#2563eb', AREA_COMMERCE_HIGH: '#1e2a78',
		AREA_INDUSTRY_LOW: '#fde68a', AREA_INDUSTRY_MIDDLE: '#eab308', AREA_INDUSTRY_HIGH: '#92400e',
		AREA_OFFICE_LOW: '#f9a8d4', AREA_OFFICE_MIDDLE: '#db2777', AREA_OFFICE_HIGH: '#7e22ce',
		AREA_TEST: '#ef4444', AREA_PLACEHOLDER: '#a3a3a3',
	};
	const areaColor = V.areaColor = (area) => AREA_COLORS[area] || '#888888';
	const TRANSIT_WIDTH = V.TRANSIT_WIDTH = 0.8;   // 2D里线路的绘制宽度(地图单位)=游戏里铁轨占地宽度
	const LANE_MARK_MIN_PX = 16;                   // 路画得比这宽才画车道标线
	const PAN_SETTLE_MS = 120;                     // CPU渲染下拖着平移时，手停下这么久就把要素层重新光栅化一次
	const GREEN_FILL = '#3fae5a77', GREEN_LINE = '#7ee08f';

	let cBase, cScene, cOver, gBase, gScene, gOver, dpr = 1;

	// ======================= 画布 =======================
	V.init = function () {
		cBase = $('cBase'); cScene = $('cScene'); cOver = $('cOver');
		gBase = cBase.getContext('2d'); gScene = cScene.getContext('2d'); gOver = cOver.getContext('2d');
		V.resize();
	};
	V.resize = function () {
		const [w, h] = UI.centerSize();
		dpr = window.devicePixelRatio || 1;
		for (const c of [cBase, cScene, cOver]) { c.width = Math.max(1, Math.floor(w * dpr)); c.height = Math.max(1, Math.floor(h * dpr)); }
		sceneView = null;
		S.dirty.base = S.dirty.scene = S.dirty.over = true;
	};
	// 当前视口的世界坐标范围(带pad，地图单位)
	function viewRect(pad) {
		const [x0, y0] = toWorld(0, 0), [x1, y1] = toWorld(cBase.width / dpr, cBase.height / dpr);
		return { x0: x0 - pad, y0: y0 - pad, x1: x1 + pad, y1: y1 + pad };
	}

	// ======================= 小工具(工具的覆盖层绘制也用) =======================
	const poly = V.poly = function (g, pts, close) {
		g.beginPath();
		for (let i = 0; i < pts.length; i++) { const p = pts[i], sx = p[0] * S.view.scale + S.view.ox, sy = p[1] * S.view.scale + S.view.oy; if (i === 0) g.moveTo(sx, sy); else g.lineTo(sx, sy); }
		if (close) g.closePath();
	};
	const label = V.label = function (g, text, sx, sy, color, align, size) {
		g.font = (size || 11) + 'px sans-serif'; g.textAlign = align || 'left'; g.lineWidth = 3; g.strokeStyle = '#000c'; g.fillStyle = color || '#fff';
		g.strokeText(text, sx, sy); g.fillText(text, sx, sy); g.textAlign = 'left';
	};
	V.ring = function (g, x, y, r, color, lw) { const [sx, sy] = toScreen(x, y); g.setLineDash([]); g.strokeStyle = color; g.lineWidth = lw || 2; g.beginPath(); g.arc(sx, sy, r, 0, Math.PI * 2); g.stroke(); };
	V.diamond = function (g, x, y) {
		const [sx, sy] = toScreen(x, y);
		g.setLineDash([]); g.fillStyle = '#4c9ffe'; g.strokeStyle = '#fff'; g.lineWidth = 1.5;
		g.beginPath(); g.moveTo(sx, sy - 6); g.lineTo(sx + 6, sy); g.lineTo(sx, sy + 6); g.lineTo(sx - 6, sy); g.closePath(); g.fill(); g.stroke();
	};
	// 吸附角度的黄色引导线。guides: [{origin,dir}](射线，画到reach) 或 [{a,b}](线段，两头各伸出一点)。
	V.guides = function (g, guides, point) {
		g.save(); g.setLineDash([2, 4]); g.strokeStyle = '#ffd24c'; g.lineWidth = 1.5;
		for (const gd of guides) {
			let p0, p1;
			if (gd.origin) {
				const reach = Math.hypot(point[0] - gd.origin[0], point[1] - gd.origin[1]) + 2;
				p0 = [gd.origin[0] - gd.dir[0] * 2, gd.origin[1] - gd.dir[1] * 2]; p1 = [gd.origin[0] + gd.dir[0] * reach, gd.origin[1] + gd.dir[1] * reach];
			} else {
				const dx = gd.b[0] - gd.a[0], dy = gd.b[1] - gd.a[1], l = Math.hypot(dx, dy) || 1, e = 3;
				p0 = [gd.a[0] - dx / l * e, gd.a[1] - dy / l * e]; p1 = [gd.b[0] + dx / l * e, gd.b[1] + dy / l * e];
			}
			poly(g, [p0, p1]); g.stroke();
		}
		g.restore();
	};
	function arrow(g, a, b, color) {
		const [ax, ay] = toScreen(a[0], a[1]), [bx, by] = toScreen(b[0], b[1]);
		g.save(); g.translate((ax + bx) / 2, (ay + by) / 2); g.rotate(Math.atan2(by - ay, bx - ax)); g.fillStyle = color; g.strokeStyle = '#000b'; g.lineWidth = 1;
		g.beginPath(); g.moveTo(6, 0); g.lineTo(-5, -5); g.lineTo(-5, 5); g.closePath(); g.fill(); g.stroke(); g.restore();
	}
	// 折线向行进方向右侧平移d(世界单位)：同一个点出现多次的环，往返重叠的线分开画。
	const offsetPts = V.offsetPts = function (pts, d) {
		const n = pts.length;
		if (n < 2) return pts;
		const nrm = (a, b) => { const dx = b[0] - a[0], dy = b[1] - a[1], l = Math.hypot(dx, dy) || 1; return [-dy / l, dx / l]; };
		return pts.map((p, i) => {
			const a = i > 0 ? nrm(pts[i - 1], p) : null, b = i < n - 1 ? nrm(p, pts[i + 1]) : null;
			let nx = (a ? a[0] : 0) + (b ? b[0] : 0), ny = (a ? a[1] : 0) + (b ? b[1] : 0);
			const l = Math.hypot(nx, ny) || 1;
			return [p[0] + nx / l * d, p[1] + ny / l * d];
		});
	};
	// 预设的显示色：按id哈希，没填id用橙色提醒。
	const presetColor = V.presetColor = function (modId) {
		if (!modId) return '#ff9f43';
		let h = 0; for (let i = 0; i < modId.length; i++) h = (h * 31 + modId.charCodeAt(i)) >>> 0;
		const hue = h % 360, c = 0.55, x = c * (1 - Math.abs((hue / 60) % 2 - 1)), m0 = 0.35;
		const [r, gg, b] = hue < 60 ? [c, x, 0] : hue < 120 ? [x, c, 0] : hue < 180 ? [0, c, x] : hue < 240 ? [0, x, c] : hue < 300 ? [x, 0, c] : [c, 0, x];
		return '#' + [r, gg, b].map((v) => Math.round((v + m0) * 255).toString(16).padStart(2, '0')).join('');
	};
	const quadWorld = V.quadWorld = (f, r) => [ME.localToWorld(f, r.x0, r.y0), ME.localToWorld(f, r.x1, r.y0), ME.localToWorld(f, r.x1, r.y1), ME.localToWorld(f, r.x0, r.y1)];
	const busColor = V.busColor = (id) => ME.routeColor('bus' + id);
	const sameItem = V.sameItem = (a, b) => a.kind === b.kind && a.ref === b.ref;

	// ======================= 底图层：地形 =======================
	const terrCanvas = document.createElement('canvas');
	let terrImage = null, terrDirty = null;
	function cellRGB(i, noWater) {
		const T = S.terrain;
		const c = ME.colorOf(T.nameAt(i), S.colors), shade = 1 + clamp(T.height[i] * 0.05, -0.45, 0.7);
		let r = c[0] * shade, gg = c[1] * shade, b = c[2] * shade;
		if (!noWater && !isNaN(T.water[i])) { r = r * 0.35 + 30 * 0.65; gg = gg * 0.35 + 90 * 0.65; b = b * 0.35 + 200 * 0.65; }
		return [clamp(r, 0, 255), clamp(gg, 0, 255), clamp(b, 0, 255)];
	}
	V.cellRGB = cellRGB;
	// 可建设视图：绿=可建设 / 红=不可建设，再叠加高度渐变(负=偏蓝变暗，正=偏暖变亮)，不显示各地形自己的颜色。
	function buildRGB(i) {
		const T = S.terrain;
		const base = T.isBuildable(i % T.w, (i / T.w) | 0) ? [70, 185, 100] : [205, 80, 70];
		const t = clamp(T.height[i] / 15, -1, 1);
		const grad = t < 0 ? [160 + (40 - 160) * -t, 160 + (70 - 160) * -t, 160 + (190 - 160) * -t] : [160 + (255 - 160) * t, 160 + (235 - 160) * t, 160 + (150 - 160) * t];
		return [base[0] * 0.55 + grad[0] * 0.45, base[1] * 0.55 + grad[1] * 0.45, base[2] * 0.55 + grad[2] * 0.45];
	}
	function paintCell(i) {
		const c = S.show.build ? buildRGB(i) : cellRGB(i, !S.show.water), d = terrImage.data, o = i * 4;
		d[o] = c[0]; d[o + 1] = c[1]; d[o + 2] = c[2]; d[o + 3] = 255;
	}
	// 地形整个换了(打开/新建)：重建整张图。
	V.rebuildTerrain = function () {
		const T = S.terrain;
		terrCanvas.width = T.w; terrCanvas.height = T.h;
		terrImage = terrCanvas.getContext('2d').createImageData(T.w, T.h);
		for (let i = 0; i < T.w * T.h; i++) paintCell(i);
		terrCanvas.getContext('2d').putImageData(terrImage, 0, 0);
		terrDirty = null; S.terrainVersion++;
		S.dirty.base = S.dirty.d3 = true;
	};
	// 只重涂颜色(显隐水面/可建设视图/改颜色)：地形数据没变，不触发等高线重算。
	V.repaintTerrain = function () {
		for (let i = 0; i < S.terrain.w * S.terrain.h; i++) paintCell(i);
		terrCanvas.getContext('2d').putImageData(terrImage, 0, 0);
		terrDirty = null; S.dirty.base = S.dirty.d3 = true;
	};
	V.markTerrainCells = function (indices) {
		const T = S.terrain;
		let r = terrDirty;
		// 可建设视图下，一个格子的高度变了会影响它3x3邻域里所有格子的可建设状态，所以外扩一圈一起重涂。
		const grow = S.show.build ? 1 : 0, seen = grow ? new Set() : null;
		for (const i of indices) {
			const x = i % T.w, y = (i / T.w) | 0;
			for (let dy = -grow; dy <= grow; dy++) for (let dx = -grow; dx <= grow; dx++) {
				const nx = x + dx, ny = y + dy;
				if (nx < 0 || ny < 0 || nx >= T.w || ny >= T.h) continue;
				const j = ny * T.w + nx;
				if (seen) { if (seen.has(j)) continue; seen.add(j); }
				if (!r) r = { x0: nx, y0: ny, x1: nx, y1: ny };
				else { if (nx < r.x0) r.x0 = nx; if (ny < r.y0) r.y0 = ny; if (nx > r.x1) r.x1 = nx; if (ny > r.y1) r.y1 = ny; }
				paintCell(j);
			}
		}
		terrDirty = r;
	};
	function flushTerrain() {
		const r = terrDirty; if (!r) return;
		terrCanvas.getContext('2d').putImageData(terrImage, 0, 0, r.x0, r.y0, r.x1 - r.x0 + 1, r.y1 - r.y0 + 1);
		terrDirty = null;
	}

	// 等高线：线段按地形版本缓存；画进离屏图层，平移时先贴位移后的旧图，隔250ms补一次(等高线可能有几十万段)。
	const contourCache = { segs: null, interval: 0, version: -1, want: 0, t: 0 };
	const contourLayer = { canvas: document.createElement('canvas'), base: '', ox: 0, oy: 0, t: 0 };
	let contourPending = false;
	function drawContours(g) {
		if (!S.show.contour) return;
		const cc = contourCache, step = S.show.contourStep, drag = S.drag;
		if (cc.version !== S.terrainVersion || cc.want !== step) {
			const now = performance.now();
			// 拖笔刷中最多每60ms重算一次(实时跟手)，松手后再算最终的。
			if (!(drag && drag.type === 'brush') || !cc.segs || now - cc.t > 60) {
				cc.t = now;
				const r = ME.contourSegments(S.terrain, step);
				cc.segs = r.segs; cc.interval = r.interval; cc.version = S.terrainVersion; cc.want = step;
			} else contourPending = true;
		}
		const segs = cc.segs;
		if (!segs || !segs.length) return;
		const v = S.view, L = contourLayer, base = cc.version + '|' + cc.interval + '|' + cBase.width + '|' + cBase.height + '|' + v.scale;
		const same = L.base === base;
		if (!(same && L.ox === v.ox && L.oy === v.oy)) {
			const now = performance.now();
			if (same && drag && drag.type === 'pan' && now - L.t < 250) contourPending = true;
			else {
				L.canvas.width = cBase.width; L.canvas.height = cBase.height;
				const lg = L.canvas.getContext('2d');
				lg.setTransform(dpr, 0, 0, dpr, 0, 0);
				const R = viewRect(0);
				const minor = new Path2D(), major = new Path2D();
				for (let i = 0; i < segs.length; i += 5) {
					const x0 = segs[i], y0 = segs[i + 1], x1 = segs[i + 2], y1 = segs[i + 3];
					if (Math.max(x0, x1) < R.x0 || Math.min(x0, x1) > R.x1 || Math.max(y0, y1) < R.y0 || Math.min(y0, y1) > R.y1) continue;
					const path = segs[i + 4] ? major : minor;
					path.moveTo(x0 * v.scale + v.ox, y0 * v.scale + v.oy); path.lineTo(x1 * v.scale + v.ox, y1 * v.scale + v.oy);
				}
				lg.lineJoin = 'round';
				lg.strokeStyle = 'rgba(45,28,12,0.40)'; lg.lineWidth = 1; lg.stroke(minor);
				lg.strokeStyle = 'rgba(35,20,6,0.80)'; lg.lineWidth = 1.8; lg.stroke(major);
				L.base = base; L.ox = v.ox; L.oy = v.oy; L.t = now;
			}
		}
		g.drawImage(L.canvas, v.ox - L.ox, v.oy - L.oy, cBase.width / dpr, cBase.height / dpr);
	}
	function drawBase() {
		flushTerrain();
		contourPending = false;
		const g = gBase, T = S.terrain, v = S.view;
		g.setTransform(dpr, 0, 0, dpr, 0, 0);
		g.fillStyle = '#15171a'; g.fillRect(0, 0, cBase.width, cBase.height);
		g.imageSmoothingEnabled = false;
		g.drawImage(terrCanvas, v.ox, v.oy, T.w * v.scale, T.h * v.scale);
		drawContours(g);
		if (v.scale >= 6) {
			g.strokeStyle = 'rgba(0,0,0,.18)'; g.lineWidth = 1; g.beginPath();
			const R = viewRect(0);
			for (let x = Math.max(0, Math.floor(R.x0)); x <= Math.min(T.w, Math.ceil(R.x1)); x++) { const sx = x * v.scale + v.ox; g.moveTo(sx, v.oy); g.lineTo(sx, v.oy + T.h * v.scale); }
			for (let y = Math.max(0, Math.floor(R.y0)); y <= Math.min(T.h, Math.ceil(R.y1)); y++) { const sy = y * v.scale + v.oy; g.moveTo(v.ox, sy); g.lineTo(v.ox + T.w * v.scale, sy); }
			g.stroke();
		}
		g.strokeStyle = '#6a7280'; g.lineWidth = 1; g.strokeRect(v.ox, v.oy, T.w * v.scale, T.h * v.scale);
	}

	// ======================= 要素层：按高度排序的绘制清单 =======================
	// 清单按 geomRev 缓存。每项：{z, cls(同高度时的先后：0绿化 1地块 1.5路口补角 2线 3节点), kind, x0,y0,x1,y1(包围盒), ...}
	// 路和线路按采样段拆开，每段带自己的高度：一条从地面爬到桥上的路，低的一半会被别的路盖住，高的一半盖住别的路。
	let items = null, itemsStamp = -1;
	const CHUNK_LEN = 4;   // 有坡度的路每这么长(地图单位)拆一段
	function chunkSegs(net, r, g, half, out, extra) {
		const a = ME.nodeOf(net, r.a), b = ME.nodeOf(net, r.b), za = a.z || 0, zb = b.z || 0;
		const flat = r.type !== 'hug' && Math.abs(za - zb) < 1e-6;
		const n = flat ? 1 : clamp(Math.ceil(g.len / CHUNK_LEN), 2, 32);
		const zOf = flat ? null : ME.profileOf(net, r, UI.ctxHeight());
		const P = g.poly, OVER = 0.06;
		for (let i = 0; i < n; i++) {
			const t0 = i / n, t1 = (i + 1) / n;
			const p0 = ME.evalQuad(g.q, t0), p1 = ME.evalQuad(g.q, t1), pts = [p0];
			for (const p of P) if (p.t > t0 + 1e-9 && p.t < t1 - 1e-9) pts.push([p.x, p.y]);
			pts.push(p1);
			// 段与段的接缝各伸出一点互相压住，免得接缝处透出底图(路的两头不伸)。
			if (i > 0) { const q = pts[1], d = Math.hypot(q[0] - p0[0], q[1] - p0[1]) || 1; pts[0] = [p0[0] - (q[0] - p0[0]) / d * OVER, p0[1] - (q[1] - p0[1]) / d * OVER]; }
			if (i < n - 1) { const q = pts[pts.length - 2], d = Math.hypot(p1[0] - q[0], p1[1] - q[1]) || 1; pts[pts.length - 1] = [p1[0] + (p1[0] - q[0]) / d * OVER, p1[1] + (p1[1] - q[1]) / d * OVER]; }
			let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
			for (const p of pts) { if (p[0] < x0) x0 = p[0]; if (p[0] > x1) x1 = p[0]; if (p[1] < y0) y0 = p[1]; if (p[1] > y1) y1 = p[1]; }
			out.push(Object.assign({ z: flat ? za : zOf((t0 + t1) / 2), cls: 2, pts, half, t0, t1, x0: x0 - half, y0: y0 - half, x1: x1 + half, y1: y1 + half }, extra));
		}
	}
	function buildItems() {
		const m = S.model, T = S.terrain, out = [];
		for (const gr of m.greens) {
			if (!gr.pts.length) continue;
			let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity, cx = 0, cy = 0;
			for (const p of gr.pts) { if (p[0] < x0) x0 = p[0]; if (p[0] > x1) x1 = p[0]; if (p[1] < y0) y0 = p[1]; if (p[1] > y1) y1 = p[1]; cx += p[0] / gr.pts.length; cy += p[1] / gr.pts.length; }
			out.push({ z: T.sampleHeight(clamp(cx, 0, T.w), clamp(cy, 0, T.h)), cls: 0, kind: 'green', gr, x0, y0, x1, y1 });
		}
		for (const li of D.lots()) {
			const cs = li.info.corners;
			out.push({ z: cs[0][2], cls: 1, kind: 'lot', li, x0: Math.min(...cs.map((c) => c[0])), y0: Math.min(...cs.map((c) => c[1])), x1: Math.max(...cs.map((c) => c[0])), y1: Math.max(...cs.map((c) => c[1])) });
		}
		for (const r of m.roads) { const g = ME.roadGeom(m, r); if (g) chunkSegs(m, r, g, ME.roadWidth(r) / 2, out, { kind: 'road', road: r, geom: g }); }
		// 路口外侧的补角：路面带只画到节点(平头)，拐弯外侧缺的楔形在这里补上(绿化填充也按同样的形状算路边)。
		const solid = (r) => r.type !== 'tunnel';
		for (const n of m.nodes) {
			for (const k of ME.junctionKites(m, n, solid)) {
				let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
				for (const p of k.pts) { if (p[0] < x0) x0 = p[0]; if (p[0] > x1) x1 = p[0]; if (p[1] < y0) y0 = p[1]; if (p[1] > y1) y1 = p[1]; }
				out.push({ z: n.z || 0, cls: 1.5, kind: 'junc', pts: k.pts, road: k.road, x0, y0, x1, y1 });
			}
			// 路口面：宽窄不同的路相接处内侧的缺口(绿化填充也按它算)
			const hull = ME.junctionHull(m, n, solid);
			if (hull) {
				let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
				for (const p of hull.pts) { if (p[0] < x0) x0 = p[0]; if (p[0] > x1) x1 = p[0]; if (p[1] < y0) y0 = p[1]; if (p[1] > y1) y1 = p[1]; }
				out.push({ z: n.z || 0, cls: 1.5, kind: 'junc', pts: hull.pts, road: hull.road, x0, y0, x1, y1 });
			}
		}
		const tv = ME.transitView(m);
		for (const c of tv.roads) { const g = ME.roadGeom(tv, c); if (g) chunkSegs(tv, c, g, TRANSIT_WIDTH / 2, out, { kind: 'tconn', conn: c, geom: g }); }
		for (const n of m.nodes) out.push({ z: (n.z || 0) + 1e-3, cls: 3, kind: 'node', n, deg: ME.nodeDegree(m, n.id), x0: n.x, y0: n.y, x1: n.x, y1: n.y });
		for (const n of tv.nodes) out.push({ z: (n.z || 0) + 1e-3, cls: 3, kind: 'tnode', n, color: ME.routeColor([...ME.tNodeRouteIds(m, n.id)][0] || ''), x0: n.x, y0: n.y, x1: n.x, y1: n.y });
		out.sort((a, b) => (a.z - b.z) || (a.cls - b.cls));
		return out;
	}
	function getItems() {
		if (!items || itemsStamp !== S.geomRev) { items = buildItems(); itemsStamp = S.geomRev; }
		return items;
	}

	// ---- 各种要素的画法(canvas API) ----
	function drawGreen(g, it, fills) {
		const gr = it.gr, m = S.model;
		if (fills) { poly(g, gr.pts, true); g.setLineDash([]); g.fillStyle = GREEN_FILL; g.fill(); g.strokeStyle = GREEN_LINE; g.lineWidth = 1.5; g.stroke(); }
		// 连到路的连接：边加粗成橙色，从边的中点连到路上的落点(路已不存在=红色)。
		const n = gr.pts.length;
		for (const link of gr.links) {
			if (link.edge < 0 || link.edge >= n) continue;
			const a = gr.pts[link.edge], b = gr.pts[(link.edge + 1) % n], ok = !!ME.resolveGreenLink(m, link), col = ok ? '#ffb347' : '#e5534b';
			g.setLineDash([]); g.strokeStyle = col; g.lineWidth = 3.5; poly(g, [a, b]); g.stroke();
			g.setLineDash([4, 3]); g.lineWidth = 1.5; poly(g, [[(a[0] + b[0]) / 2, (a[1] + b[1]) / 2], [link.x, link.y]]); g.stroke(); g.setLineDash([]);
			const [tx, ty] = toScreen(link.x, link.y); g.fillStyle = col; g.beginPath(); g.arc(tx, ty, 3, 0, Math.PI * 2); g.fill();
		}
		if (S.tool === 'green') {
			g.fillStyle = '#ffffff'; g.strokeStyle = '#1a5a2a'; g.lineWidth = 1.5;
			for (const p of gr.pts) { const [sx, sy] = toScreen(p[0], p[1]); g.beginPath(); g.arc(sx, sy, 3.5, 0, Math.PI * 2); g.fill(); g.stroke(); }
		}
	}
	function drawLot(g, it, fills) {
		const li = it.li, lot = li.lot;
		if (fills && li.inner) { poly(g, li.inner, true); g.setLineDash([]); g.fillStyle = areaColor(lot.area) + '88'; g.fill(); g.strokeStyle = areaColor(lot.area); g.lineWidth = 1.5; g.stroke(); }
		if (!lot.presets || !lot.presets.length) return;
		const rep = D.replays().get(lot.id);
		if (!rep) return;
		// 预设和剩下的自由地块轮廓(小路缝隙一目了然)
		g.setLineDash([4, 4]); g.strokeStyle = 'rgba(255,255,255,0.35)'; g.lineWidth = 1;
		for (const sub of rep.pool) { poly(g, quadWorld(rep.frame, sub), true); g.stroke(); }
		g.setLineDash([]);
		lot.presets.forEach((p, i) => {
			const step = rep.steps[i], col = presetColor(p.modId);
			if (!step.placed) { poly(g, quadWorld(rep.frame, p), true); g.setLineDash([3, 3]); g.strokeStyle = '#ff4d4d'; g.lineWidth = 2; g.stroke(); g.setLineDash([]); return; }
			const pts = quadWorld(rep.frame, step.placed);
			poly(g, pts, true); g.fillStyle = col + '99'; g.fill(); g.strokeStyle = col; g.lineWidth = 2; g.stroke();
		});
	}
	// 预设的名字(覆盖层)：画得够宽才写。
	function lotLabels(g, it) {
		const lot = it.li.lot;
		if (!lot.presets || !lot.presets.length) return;
		const rep = D.replays().get(lot.id);
		if (!rep) return;
		lot.presets.forEach((p, i) => {
			const step = rep.steps[i];
			if (!step.placed) return;
			const pts = quadWorld(rep.frame, step.placed);
			if (Math.hypot(pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]) * S.view.scale <= 40) return;
			const [sx, sy] = toScreen((pts[0][0] + pts[2][0]) / 2, (pts[0][1] + pts[2][1]) / 2);
			label(g, p.name ? `${p.name}` : (p.modId || '(未填id)'), sx, sy + 4, '#fff', 'center');
		});
	}
	// 车道标线(只在路画得够宽时)：双向=一条黄线画在两个行车方向的分界上；单行道=沿车行道中线的方向箭头。只画 [t0,t1] 这一段。
	// 方向约定：lanes前三项=side0=前进方向(a→b)的右手边，通行方向 a→b；后三项=side1，通行方向 b→a。
	// 返回 {two, width, line:[[sx,sy]...]} 或 {two:false, arrows:[[4个屏幕点]...]}；路画得太窄时返回null。
	function laneMarkGeom(it) {
		const r = it.road, v = S.view, LW = ME.LANE_WIDTH, ln = r.lanes;
		const w0 = (ln[0] + ln[1] + ln[2]) * LW, total = w0 + (ln[3] + ln[4] + ln[5]) * LW;
		if (total * v.scale < LANE_MARK_MIN_PX || ln[0] + ln[3] === 0) return null;
		const two = ln[0] > 0 && ln[3] > 0, divider = total / 2 - w0;
		const centerOff = two ? divider : (ln[0] > 0 ? divider + ln[0] * LW / 2 : divider - ln[3] * LW / 2);
		const q = it.geom.q, lenPx = it.geom.len * (it.t1 - it.t0) * v.scale;
		const N = Math.max(2, Math.min(200, Math.ceil(lenPx / 5))), pts = [];
		for (let i = 0; i <= N; i++) {
			const t = it.t0 + (it.t1 - it.t0) * i / N, p = ME.evalQuad(q, t), f = ME.tangentAt(q, t) || [1, 0];
			const [sx, sy] = toScreen(p[0], p[1]), off = centerOff * v.scale;
			pts.push({ x: sx - f[1] * off, y: sy + f[0] * off, fx: f[0], fy: f[1] });
		}
		if (two) return { two: true, width: Math.max(1.5, Math.min(3, 0.08 * v.scale)), line: pts.map((p) => [p.x, p.y]) };
		const forward = ln[0] > 0, lanePx = (forward ? ln[0] : ln[3]) * LW * v.scale;
		const sz = Math.max(4, Math.min(11, lanePx * 0.35)), spacing = Math.max(36, sz * 6), arrows = [];
		let acc = spacing / 2;
		for (let i = 1; i < pts.length; i++) {
			const a = pts[i - 1], b = pts[i];
			acc -= Math.hypot(b.x - a.x, b.y - a.y);
			if (acc > 0) continue;
			acc += spacing;
			let dx = b.fx, dy = b.fy; if (!forward) { dx = -dx; dy = -dy; }
			const nx = -dy, ny = dx;
			arrows.push([[b.x + dx * sz, b.y + dy * sz], [b.x - dx * sz * 0.7 + nx * sz * 0.75, b.y - dy * sz * 0.7 + ny * sz * 0.75],
				[b.x - dx * sz * 0.25, b.y - dy * sz * 0.25], [b.x - dx * sz * 0.7 - nx * sz * 0.75, b.y - dy * sz * 0.7 - ny * sz * 0.75]]);
		}
		return { two: false, arrows };
	}
	const LANE_YELLOW = '#f5c518', LANE_ARROW = '#5fd4ff';
	function drawLaneMarks(g, it) {
		const mk = laneMarkGeom(it);
		if (!mk) return;
		g.setLineDash([]);
		if (mk.two) {
			g.strokeStyle = LANE_YELLOW; g.lineWidth = mk.width; g.lineCap = 'butt';
			g.beginPath(); mk.line.forEach((p, i) => { if (i === 0) g.moveTo(p[0], p[1]); else g.lineTo(p[0], p[1]); }); g.stroke();
		} else {
			g.fillStyle = LANE_ARROW; g.strokeStyle = '#000a'; g.lineWidth = 1; g.lineJoin = 'round';
			for (const a of mk.arrows) { g.beginPath(); a.forEach((p, i) => { if (i === 0) g.moveTo(p[0], p[1]); else g.lineTo(p[0], p[1]); }); g.closePath(); g.fill(); g.stroke(); }
		}
	}
	function drawRoad(g, it, fills) {
		const r = it.road;
		if (fills) {
			poly(g, it.pts); g.lineCap = 'butt'; g.lineJoin = 'round';
			g.strokeStyle = ROAD_COLORS[r.type]; g.lineWidth = Math.max(2, it.half * 2 * S.view.scale);
			g.setLineDash(r.type === 'tunnel' ? [8, 5] : []); g.stroke(); g.setLineDash([]);
		}
		if (fills) drawLaneMarks(g, it);   // CPU渲染模式下标线也画进CPU缓冲(保持高度顺序)，见 renderScene
	}
	// 线路连线：颜色按route id，类型用花纹区分(桥=深色底边，贴合地形=细一点，地形贴合路面=中间一条深色线，隧道口/隧道=虚线)；没填id=红色点线。
	function transitStrokes(c, w) {
		const col = ME.routeColor(c.routeId), out = [];
		if (c.type === 'bridge') out.push({ w: w + 3, color: '#222222' });
		out.push({ w: c.type === 'hug' ? w * 0.65 : w, color: col, dash: c.type === 'mouth' ? [7, 3] : c.type === 'tunnel' ? [3, 4] : null });
		if (c.type === 'fit') out.push({ w: Math.max(1, w * 0.25), color: '#000000aa' });
		if (!c.routeId) out.push({ w: 1.5, color: '#ff4d4d', dash: [2, 6] });
		return out;
	}
	function drawTConn(g, it) {
		g.lineCap = 'butt'; g.lineJoin = 'round';
		for (const s of transitStrokes(it.conn, Math.max(2, TRANSIT_WIDTH * S.view.scale))) {
			poly(g, it.pts); g.setLineDash(s.dash || []); g.strokeStyle = s.color; g.lineWidth = s.w; g.stroke();
		}
		g.setLineDash([]);
	}
	function zLabel(g, n, sx, sy) { if (Math.abs(n.z || 0) > 1e-6) label(g, 'z' + (n.z || 0).toFixed(1), sx + 7, sy - 6, '#ffe9a8'); }
	function drawNode(g, it) {
		const n = it.n, [sx, sy] = toScreen(n.x, n.y);
		g.setLineDash([]); g.fillStyle = n.extern ? '#ff5e5e' : (it.deg === 2 ? '#cbd5e1' : '#fff'); g.strokeStyle = '#111'; g.lineWidth = 1.5;
		g.beginPath();
		if (n.extern) g.rect(sx - 5, sy - 5, 10, 10); else g.arc(sx, sy, it.deg === 2 ? 3 : 4.5, 0, Math.PI * 2);
		g.fill(); g.stroke();
		// 关掉红绿灯的路口：红圈加一道斜杠
		if (n.signal === false && it.deg >= 3) {
			g.strokeStyle = '#ff5e5e'; g.lineWidth = 2; g.beginPath(); g.arc(sx, sy, 8, 0, Math.PI * 2); g.moveTo(sx - 5.6, sy + 5.6); g.lineTo(sx + 5.6, sy - 5.6); g.stroke();
		}
	}
	function drawTNode(g, it) {
		const n = it.n, [sx, sy] = toScreen(n.x, n.y);
		g.setLineDash([]); g.fillStyle = it.color; g.strokeStyle = '#111'; g.lineWidth = 1.5;
		g.beginPath();
		if (n.extern) g.rect(sx - 6, sy - 6, 12, 12); else g.arc(sx, sy, 5, 0, Math.PI * 2);
		g.fill(); g.stroke();
	}

	// ---- 线路环(只在线路·环子模式显示) ----
	const loopHasRepeat = V.loopHasRepeat = (list) => list.some((it, i) => list.findIndex((o) => sameItem(o, it)) !== i);
	// 一个点只画一个标记，序号列出它在环里的每一次经过(如 1·4)。picked=选中的那一项下标(高亮它所在的标记)。
	// what: 'marks'=只画标记(要素层)，'text'=只写序号(覆盖层)，省略=都画(工具的预览)。
	V.drawLoopMarkers = function (g, list, col, picked, what) {
		const m = S.model, pres = D.presets(), groups = new Map();
		list.forEach((it, i) => { const k = it.kind + ':' + it.ref; if (!groups.has(k)) groups.set(k, { it, idx: [] }); groups.get(k).idx.push(i); });
		for (const { it, idx } of groups.values()) {
			let pos = null;
			if (it.kind === 'node') { const n = ME.tNodeOf(m, it.ref); if (n) pos = [n.x, n.y]; } else { const p = pres.get(it.ref); if (p) pos = [p.cx, p.cy]; }
			if (!pos) continue;
			const [sx, sy] = toScreen(pos[0], pos[1]), on = idx.includes(picked);
			const anyStop = it.kind === 'preset' && idx.some((i) => list[i].stop);
			if (what !== 'text') {
				g.setLineDash([]); g.lineWidth = on ? 3.5 : 2; g.strokeStyle = on ? '#fff' : '#111'; g.fillStyle = it.kind === 'preset' ? (anyStop ? col : '#15171a') : col + 'cc';
				if (it.kind === 'preset') { g.beginPath(); g.rect(sx - 7, sy - 7, 14, 14); g.fill(); g.stroke(); g.lineWidth = 2; g.strokeStyle = col; g.strokeRect(sx - 7, sy - 7, 14, 14); }
				else { g.beginPath(); g.arc(sx, sy, 6, 0, Math.PI * 2); g.fill(); g.stroke(); }
			}
			if (what !== 'marks') label(g, idx.map((i) => String(i + 1) + (it.kind === 'preset' && list[i].stop ? '停' : '')).join('·'), sx, sy - 11, '#fff', 'center');
		}
	};
	// closed=false 时不画末项→首项那一段(正在连的环)。
	V.drawLoop = function (g, loop, opts) {
		opts = opts || {};
		const col = ME.routeColor(loop.routeId), on = !!opts.selected;
		let segs = ME.loopSegments(S.model, loop, D.presets());
		if (opts.open) segs = segs.filter((s) => s.to !== 0);
		const shift = loopHasRepeat(loop.items) ? 4 / S.view.scale : 0;
		for (const seg of segs) {
			const pts = shift ? offsetPts(seg.pts, shift) : seg.pts;
			poly(g, pts);
			if (seg.kind === 'path') { g.setLineDash([]); g.strokeStyle = on ? '#ffffffcc' : col + '88'; g.lineWidth = on ? 11 : 9; g.lineCap = 'round'; g.stroke(); g.lineCap = 'butt'; }
			else { g.setLineDash([7, 5]); g.strokeStyle = on ? '#fff' : col; g.lineWidth = on ? 3 : 2.5; g.stroke(); g.setLineDash([]); }
			if (pts.length >= 2) { const k = Math.floor((pts.length - 1) / 2); arrow(g, pts[k], pts[k + 1], on ? '#fff' : col); }
		}
		V.drawLoopMarkers(g, loop.items, col, opts.picked, opts.noText ? 'marks' : undefined);
	};
	// ---- 公交 ----
	V.drawBusStop = function (g, stop, col, text, selected) {
		const p = ME.busStopPoint(S.model, stop);
		if (!p) return;
		const [sx, sy] = toScreen(p.x, p.y);
		g.setLineDash([]); g.fillStyle = col; g.strokeStyle = selected ? '#4c9ffe' : '#111'; g.lineWidth = selected ? 3 : 1.5;
		g.beginPath(); g.rect(sx - 6, sy - 6, 12, 12); g.fill(); g.stroke();
		g.fillStyle = '#fff'; g.beginPath();   // 行车方向小三角
		g.moveTo(sx + p.fx * 4, sy + p.fy * 4); g.lineTo(sx - p.fx * 2 - p.fy * 3, sy - p.fy * 2 + p.fx * 3); g.lineTo(sx - p.fx * 2 + p.fy * 3, sy - p.fy * 2 - p.fx * 3); g.closePath(); g.fill();
		if (text !== undefined && text !== '') label(g, String(text), sx, sy - 10, '#fff', 'center');
	};
	const busAlpha = () => (S.tool === 'transit' ? (UI.tools.transit.sub === 'bus' ? 1 : 0.5) : 0.35);
	const busStopText = (s, i) => (s.name ? `${i + 1} ${s.name}` : i + 1);
	function drawBus(g) {
		const m = S.model, lines = m.transit.roadLines || [];
		if (!lines.length) return;
		g.save();
		g.globalAlpha = busAlpha();
		g.lineCap = 'round'; g.lineJoin = 'round';
		for (const line of lines) {
			const col = busColor(line.id), n = line.stops.length;
			D.busLineHops(line).forEach((hop, i) => {
				if (hop) { poly(g, hop.pts); g.setLineDash([]); g.strokeStyle = col; g.lineWidth = 3.5; g.stroke(); }
				else {   // 开不通(路网被改过)：红色虚线直连
					const a = ME.busStopPoint(m, line.stops[i]), b = ME.busStopPoint(m, line.stops[(i + 1) % n]);
					if (a && b) { poly(g, [[a.x, a.y], [b.x, b.y]]); g.setLineDash([7, 5]); g.strokeStyle = '#ff4d4d'; g.lineWidth = 2.5; g.stroke(); g.setLineDash([]); }
				}
			});
			line.stops.forEach((s) => V.drawBusStop(g, s, col));
		}
		g.restore();
	}

	// ---- 文字标注(覆盖层)：节点高度、预设名、环的序号、公交站序号和站名。每次都按当前视图现画，字号不随缩放变。 ----
	function drawLabels(g) {
		const m = S.model, R = viewRect(2), transitDim = S.tool === 'transit' ? 1 : 0.5;
		for (const it of getItems()) {
			if (it.x1 < R.x0 || it.x0 > R.x1 || it.y1 < R.y0 || it.y0 > R.y1) continue;
			if (it.kind === 'lot') lotLabels(g, it);
			else if (it.kind === 'node' || it.kind === 'tnode') {
				if (Math.abs(it.n.z || 0) <= 1e-6) continue;
				const [sx, sy] = toScreen(it.n.x, it.n.y);
				g.globalAlpha = it.kind === 'tnode' ? transitDim : 1;
				zLabel(g, it.n, sx, sy);
			}
		}
		g.globalAlpha = 1;
		if (S.tool === 'transit' && UI.tools.transit.sub === 'loop') for (const l of m.transit.loops) V.drawLoopMarkers(g, l.items, ME.routeColor(l.routeId), undefined, 'text');
		const lines = m.transit.roadLines || [];
		if (lines.length && (busAlpha() === 1 || S.view.scale > 4)) {
			g.globalAlpha = busAlpha();
			for (const line of lines) line.stops.forEach((s, i) => {
				const p = ME.busStopPoint(m, s);
				if (!p || p.x < R.x0 || p.x > R.x1 || p.y < R.y0 || p.y > R.y1) return;
				const [sx, sy] = toScreen(p.x, p.y);
				label(g, String(busStopText(s, i)), sx, sy - 10, '#fff', 'center');
			});
			g.globalAlpha = 1;
		}
	}

	// ---- 整层 ----
	let sceneView = null, lastZoomAt = 0, lastScale = 0, lastMoveAt = 0, lastOx = 0, lastOy = 0, sceneFast = false;   // sceneFast=上一次是拖动中的临时快速画法，拖完要补一次正式的
	function renderScene() {
		const g = gScene, v = S.view, W = cScene.width, H = cScene.height, m = S.model;
		g.setTransform(dpr, 0, 0, dpr, 0, 0);
		g.clearRect(0, 0, W, H);
		const R = viewRect(0), list = getItems().filter((it) => !(it.x1 < R.x0 || it.x0 > R.x1 || it.y1 < R.y0 || it.y0 > R.y1));
		const transitDim = S.tool === 'transit' ? 1 : 0.5;
		// 拖节点/把手/顶点时每帧都要重画要素层：CPU渲染太慢，拖动过程中临时用canvas画，松手后再光栅化。
		const dragging = S.drag && S.drag.started && S.drag.type !== 'pan' && S.drag.type !== 'brush';
		const cpu = S.show.cpu && !dragging;
		sceneFast = S.show.cpu && !cpu;
		if (cpu) {
			// 实心图形(绿化/地块/路/线路)按高度顺序画进CPU缓冲，一次贴上去；标线、节点、文字再用canvas画在上面。
			const RS = UI.raster, px = (pts) => pts.map((p) => [(p[0] * v.scale + v.ox) * dpr, (p[1] * v.scale + v.oy) * dpr]);
			RS.begin(W, H);
			const dimHex = transitDim < 1 ? '80' : '';
			for (const it of list) {
				if (it.kind === 'green') { const p = px(it.gr.pts); RS.fill(p, GREEN_FILL); RS.outline(p, GREEN_LINE, 1.5 * dpr); }
				else if (it.kind === 'lot' && it.li.inner) { const p = px(it.li.inner), c = areaColor(it.li.lot.area); RS.fill(p, c + '88'); RS.outline(p, c, 1.5 * dpr); }
				else if (it.kind === 'junc') RS.fill(px(it.pts), ROAD_COLORS[it.road.type]);
				else if (it.kind === 'road') {
					RS.line(px(it.pts), Math.max(2, it.half * 2 * v.scale) * dpr, ROAD_COLORS[it.road.type], it.road.type === 'tunnel' ? [8 * dpr, 5 * dpr] : null);
					const mk = laneMarkGeom(it), dp = (pts) => pts.map((p) => [p[0] * dpr, p[1] * dpr]);
					if (mk && mk.two) RS.line(dp(mk.line), mk.width * dpr, LANE_YELLOW);
					else if (mk) for (const a of mk.arrows) RS.fill(dp(a), LANE_ARROW);
				}
				else if (it.kind === 'tconn') for (const s of transitStrokes(it.conn, Math.max(2, TRANSIT_WIDTH * v.scale))) {
					RS.line(px(it.pts), s.w * dpr, s.color.length === 7 ? s.color + dimHex : s.color, s.dash ? [s.dash[0] * dpr, s.dash[1] * dpr] : null);
				}
			}
			RS.flush(g);
		}
		for (const it of list) {
			if (it.kind === 'green') drawGreen(g, it, !cpu);
			else if (it.kind === 'lot') drawLot(g, it, !cpu);
			else if (it.kind === 'junc') { if (!cpu) { poly(g, it.pts, true); g.fillStyle = ROAD_COLORS[it.road.type]; g.fill(); } }
			else if (it.kind === 'road') drawRoad(g, it, !cpu);
			else if (it.kind === 'tconn') { if (!cpu) { g.globalAlpha = transitDim; drawTConn(g, it); g.globalAlpha = 1; } }
			else if (it.kind === 'node') drawNode(g, it);
			else if (it.kind === 'tnode') { g.globalAlpha = transitDim; drawTNode(g, it); g.globalAlpha = 1; }
		}
		// 线路环只在"线路·独立路线环"子模式显示；公交线一直显示(不在该子模式时调淡)。
		if (S.tool === 'transit' && UI.tools.transit.sub === 'loop') for (const l of m.transit.loops) V.drawLoop(g, l, { noText: true });
		drawBus(g);
		sceneView = { scale: v.scale, ox: v.ox, oy: v.oy };
		cScene.style.transform = '';
	}

	// ======================= 覆盖层 =======================
	// 把一个元素引用画成高亮。style: {color, width, fill?}
	V.drawRef = function (g, ref, style) {
		const m = S.model, color = style.color, lw = style.width || 2.5;
		g.setLineDash([]); g.lineJoin = 'round'; g.lineCap = 'round';
		const ringAt = (x, y, r) => V.ring(g, x, y, r, color, lw);
		switch (ref.kind) {
			case 'node': { const n = ME.nodeOf(m, ref.id); if (n) ringAt(n.x, n.y, 7); break; }
			case 'tnode': { const n = ME.tNodeOf(m, ref.id); if (n) ringAt(n.x, n.y, 8); break; }
			case 'nodes': for (const id of ref.ids) { const n = ME.nodeOf(m, id); if (n) ringAt(n.x, n.y, 7); } break;
			case 'tnodes': for (const id of ref.ids) { const n = ME.tNodeOf(m, id); if (n) ringAt(n.x, n.y, 8); } break;
			case 'road': case 'tconn': {
				const pts = UI.refPoints(ref); if (!pts) break;
				const r = ref.kind === 'road' ? ME.roadOf(m, ref.id) : null;
				const w = (r ? ME.roadWidth(r) : TRANSIT_WIDTH) * S.view.scale;
				poly(g, pts); g.strokeStyle = color; g.lineWidth = style.thick ? Math.max(4, w + 4) : Math.max(1.5, w * 0.25); g.lineCap = 'butt'; g.stroke();
				break;
			}
			case 'lot': {
				const li = D.lotInfo(ref.id); if (!li) break;
				poly(g, li.inner || li.info.corners, true); g.strokeStyle = color; g.lineWidth = lw; if (style.fill) { g.fillStyle = style.fill; g.fill(); } g.stroke();
				break;
			}
			case 'preset': case 'green': {
				const pts = UI.refPoints(ref); if (!pts) break;
				poly(g, pts, true); g.strokeStyle = color; g.lineWidth = lw + 0.5; if (style.fill) { g.fillStyle = style.fill; g.fill(); } g.stroke();
				if (ref.vertex !== undefined && pts[ref.vertex]) ringAt(pts[ref.vertex][0], pts[ref.vertex][1], 7);   // 悬停在某个顶点上(按住Alt可以拖它)
				break;
			}
			case 'tloop': { const l = ME.tLoopOf(m, ref.id); if (l) V.drawLoop(g, l, { selected: true, picked: ref.index }); break; }
			case 'bline': { const pts = UI.refPoints(ref); if (pts) { poly(g, pts); g.strokeStyle = color; g.lineWidth = 6; g.globalAlpha = 0.75; g.stroke(); g.globalAlpha = 1; } break; }
			case 'bstop': { const h = ME.busStopOf(m, ref.id), p = h && ME.busStopPoint(m, h.stop); if (p) ringAt(p.x, p.y, 10); break; }
		}
	};
	const SEL = { color: '#ffffff', width: 2.5 }, SEL_POINT = { color: '#4c9ffe', width: 3 }, HOVER = { color: '#4cff9e', width: 2.5, fill: '#4cff9e22', thick: true };
	const isPointKind = (k) => k === 'node' || k === 'tnode' || k === 'nodes' || k === 'tnodes' || k === 'bstop';
	function drawOverlay(now) {
		const g = gOver;
		g.setTransform(dpr, 0, 0, dpr, 0, 0);
		g.clearRect(0, 0, cOver.width, cOver.height);
		g.save(); drawLabels(g); g.restore();
		if (S.sel) V.drawRef(g, S.sel, isPointKind(S.sel.kind) ? SEL_POINT : SEL);
		if (S.hover) V.drawRef(g, S.hover, HOVER);
		const tool = UI.tool();
		// 非选择模式下按住Alt=在选择：只显示悬停高亮(和选择模式一样)，不画"新建"的鼠标预览；拖拽中照常画(吸附引导线)。
		// 正画到一半时(比如画路中途用 Alt+滚轮调高度)预览照常画。
		const picking = S.alt && S.tool !== 'select' && !S.drag && !(tool && tool.drawing && tool.drawing());
		if (tool && tool.overlay) { g.save(); tool.overlay(g, picking ? null : S.mouse, picking); g.restore(); }
		if (S.hover && S.mouse && !S.drag) {
			const [hx, hy] = toScreen(S.mouse[0], S.mouse[1]);
			label(g, UI.refName(S.hover), hx + 14, hy - 10, '#b9ffd9', 'left', 12);
		}
		const d = S.drag;
		if (d && d.type === 'box' && d.moved) {
			const [bx0, by0] = toScreen(Math.min(d.x0, d.x1), Math.min(d.y0, d.y1)), [bx1, by1] = toScreen(Math.max(d.x0, d.x1), Math.max(d.y0, d.y1));
			g.fillStyle = 'rgba(76,159,254,0.15)'; g.fillRect(bx0, by0, bx1 - bx0, by1 - by0);
			g.setLineDash([5, 3]); g.strokeStyle = '#4c9ffe'; g.lineWidth = 1.5; g.strokeRect(bx0, by0, bx1 - bx0, by1 - by0); g.setLineDash([]);
		}
		// 闪烁提示(点了警告/列表项)：约1.6秒，三下。
		const f = S.flash;
		if (f) {
			const t = (now - f.t0) / 1600;
			if (t >= 1) S.flash = null;
			else {
				const a = 0.35 + 0.65 * Math.abs(Math.sin(t * Math.PI * 3));
				g.save(); g.globalAlpha = a;
				for (const r of f.refs) V.drawRef(g, r, { color: '#ffd24c', width: 4.5, fill: '#ffd24c33', thick: true });
				// 再套一个大圈，元素很小的时候也一眼能找到
				let cx = 0, cy = 0, n = 0;
				for (const r of f.refs) { const pts = UI.refPoints(r); if (pts) for (const p of pts) { cx += p[0]; cy += p[1]; n++; } }
				const c = f.at || (n ? [cx / n, cy / n] : null);
				if (c) V.ring(g, c[0], c[1], 18 + 10 * (1 - a), '#ffd24c', 3);
				g.restore();
			}
		}
	}

	// ======================= 每帧 =======================
	V.frame = function (now) {
		const d = S.dirty, v = S.view;
		if (d.base || contourPending) { drawBase(); d.base = false; }
		const rv = sceneView;
		const viewSame = rv && rv.scale === v.scale && rv.ox === v.ox && rv.oy === v.oy;
		// 缩放"刚发生"才算交互中。(以前写成"当前比例和上次渲染时不一样"，CPU渲染下缩放后旧图一直被拉伸顶着、永远等不到重画，
		//  之后再平移，新移进来的区域就一直是空的。)
		if (v.scale !== lastScale) { if (lastScale) lastZoomAt = now; lastScale = v.scale; }
		if (sceneFast && !S.drag) d.scene = true;
		if (d.scene || !viewSame) {
			// 拖着平移时手一停下(不用松开)就补画，新移进来的区域马上出现；手在动的时候不画(CPU光栅化一次几十毫秒，边拖边画会一顿一顿的)。
			if (v.ox !== lastOx || v.oy !== lastOy) { lastMoveAt = now; lastOx = v.ox; lastOy = v.oy; }
			const panning = S.drag && S.drag.type === 'pan';
			const interacting = (panning && now - lastMoveAt < PAN_SETTLE_MS) || now - lastZoomAt < 200;
			if (S.show.cpu && rv && !d.scene && interacting) {
				// CPU渲染模式下平移/缩放进行中：旧图用CSS变换顶着，停下来再光栅化。
				const k = v.scale / rv.scale;
				cScene.style.transform = `translate(${v.ox - rv.ox * k}px, ${v.oy - rv.oy * k}px) scale(${k})`;
			} else {
				const t0 = performance.now();
				renderScene();
				V.stats.scene = performance.now() - t0; V.stats.sceneCount++;
				d.scene = false;
			}
		}
		if (!viewSame) d.over = true;   // 文字标注在覆盖层，视图一变就要跟着重画
		if (d.over || S.flash) { const t0 = performance.now(); drawOverlay(now); V.stats.over = performance.now() - t0; d.over = false; }
	};
	// 帧耗时统计(毫秒)：要素层最近一次重画、覆盖层最近一次重画、要素层重画次数。性能对比和调试用。
	V.stats = { scene: 0, over: 0, sceneCount: 0 };
})();
