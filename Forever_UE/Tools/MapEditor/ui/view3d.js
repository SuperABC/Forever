// 3D 视图(three.js r149，vendor/)：只读预览。地形按格子画，路/线路按导出的段画(所见即所得)，地块/预设/绿化画成薄片。
// 左键拖=旋转，右键/中键拖=平移，滚轮=缩放。场景只在数据变了才重建，相机/尺寸没变不重画。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, D = UI.D, $ = UI.$, clamp = UI.clamp, V = UI.view;
	const V3 = UI.view3d = {};
	let r3 = null;
	const KIND_COLORS = { ground: 0x40454d, hug: 0x5f7f4a, fit: 0x4a7f7f, mouth: 0x7a4b9a, tunnel: 0xb46ae0, bridge: 0xe0962f };
	const LOT_LIFT = 0.2, PRESET_LIFT = 0.35, GREEN_LIFT = 0.25;

	UI.setMode3d = function (on) {
		S.mode3d = on;
		for (const id of ['cBase', 'cScene', 'cOver']) $(id).style.display = on ? 'none' : 'block';
		$('c3dWrap').style.display = on ? 'block' : 'none';
		if (on) { if (!r3) init(); V3.resize(); S.dirty.d3 = true; } else UI.viewChanged();
		UI.renderTop();
	};
	function init() {
		const canvas = $('c3d');
		const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
		const scene = new THREE.Scene();
		scene.background = new THREE.Color(0x15171a);
		const camera = new THREE.PerspectiveCamera(50, 1, 0.1, 5000);
		scene.add(new THREE.HemisphereLight(0xffffff, 0x445566, 0.5));
		const sun = new THREE.DirectionalLight(0xffffff, 0.45); sun.position.set(-1, 2, 1); scene.add(sun);
		r3 = { renderer, scene, camera, root: new THREE.Group(), lastKey: '', cam: { yaw: 0.6, pitch: 0.8, dist: Math.max(S.terrain.w, S.terrain.h) * 0.9, target: new THREE.Vector3(S.terrain.w / 2, 0, S.terrain.h / 2) } };
		scene.add(r3.root);
		let d3 = null;
		canvas.addEventListener('contextmenu', (e) => e.preventDefault());
		canvas.addEventListener('mousedown', (e) => { UI.commitFocusedInput(); d3 = { x: e.clientX, y: e.clientY, button: e.button }; });
		window.addEventListener('mouseup', () => { d3 = null; });
		window.addEventListener('mousemove', (e) => {
			if (!d3 || !S.mode3d) return;
			const dx = e.clientX - d3.x, dy = e.clientY - d3.y; d3.x = e.clientX; d3.y = e.clientY;
			const c = r3.cam;
			if (d3.button === 0) { c.yaw -= dx * 0.005; c.pitch = clamp(c.pitch + dy * 0.005, 0.05, 1.55); }
			else {
				const k = c.dist * 0.0015;
				const right = new THREE.Vector3(Math.cos(c.yaw), 0, -Math.sin(c.yaw)), fwd = new THREE.Vector3(-Math.sin(c.yaw), 0, -Math.cos(c.yaw));
				c.target.addScaledVector(right, -dx * k).addScaledVector(fwd, dy * k);
			}
		});
		canvas.addEventListener('wheel', (e) => { e.preventDefault(); r3.cam.dist = clamp(r3.cam.dist * (e.deltaY < 0 ? 0.88 : 1.14), 5, 4000); }, { passive: false });
	}
	V3.resize = function () {
		if (!r3) return;
		const [w, h] = UI.centerSize();
		r3.renderer.setPixelRatio(window.devicePixelRatio || 1);
		r3.renderer.setSize(w, h, false);
		r3.camera.aspect = w / Math.max(1, h); r3.camera.updateProjectionMatrix();
		r3.lastKey = '';
	};
	function bezier3(points, t) {
		const pts = points.map((p) => p.slice());
		for (let n = pts.length - 1; n > 0; n--) for (let i = 0; i < n; i++) for (let k = 0; k < 3; k++) pts[i][k] = pts[i][k] * (1 - t) + pts[i + 1][k] * t;
		return pts[0];
	}
	function disposeGroup(group) {
		while (group.children.length) { const c = group.children.pop(); if (c.geometry) c.geometry.dispose(); if (c.material) c.material.dispose(); }
	}
	const mesh = (positions, material, index) => {
		const geo = new THREE.BufferGeometry();
		geo.setAttribute('position', new THREE.Float32BufferAttribute(positions, 3));
		if (index) { geo.setIndex(index); geo.computeVertexNormals(); }
		return new THREE.Mesh(geo, material);
	};
	const lines = (positions, color) => {
		const geo = new THREE.BufferGeometry(); geo.setAttribute('position', new THREE.Float32BufferAttribute(positions, 3));
		return new THREE.LineSegments(geo, new THREE.LineBasicMaterial({ color }));
	};
	// 一段三次Bezier(3D控制点 pts=[x,高,y])画成宽width的带子，追加到bucket；桥每隔3单位记一根桥墩线。
	function ribbon(bucket, pts, width, hasCurve, kind, pillars, state) {
		const T = S.terrain, n = hasCurve ? 12 : 1, base = bucket.p.length / 3, lift = 0.05;
		for (let k = 0; k <= n; k++) {
			const p = bezier3(pts, k / n), q = bezier3(pts, Math.min(1, (k + 0.01) / n)), r = bezier3(pts, Math.max(0, (k - 0.01) / n));
			let tx = q[0] - r[0], tz = q[2] - r[2]; const tl = Math.hypot(tx, tz) || 1; tx /= tl; tz /= tl;
			const lx = -tz * width / 2, lz = tx * width / 2;
			bucket.p.push(p[0] + lx, p[1] + lift, p[2] + lz, p[0] - lx, p[1] + lift, p[2] - lz);
			if (k > 0) { const i0 = base + (k - 1) * 2; bucket.i.push(i0, i0 + 1, i0 + 2, i0 + 1, i0 + 3, i0 + 2); }
			if (kind === 'bridge' && (!state.prev || Math.hypot(p[0] - state.prev[0], p[2] - state.prev[2]) > 3)) {
				const th = T.sampleHeight(p[0], p[2]);
				if (p[1] - th > 0.05) pillars.push(p[0], th, p[2], p[0], p[1], p[2]);
				state.prev = p;
			}
		}
	}
	function build() {
		disposeGroup(r3.root);
		const T = S.terrain, m = S.model, root = r3.root;
		// 地形：element(x,y)=[x,x+1]x[y,y+1]一块面片，整格一个颜色；四角高度取格点高度。flatShading：坡面的暗色只留在坡面自己那一格。
		// 格子数超过1024x1024时每 step×step 格合成一块。
		const step = Math.max(1, Math.ceil(Math.max(T.w, T.h) / 1024));
		const bw = Math.ceil(T.w / step), bh = Math.ceil(T.h / step);
		const HL = (x, y) => T.height[Math.min(T.h - 1, y) * T.w + Math.min(T.w - 1, x)];
		const pos = new Float32Array(bw * bh * 12), col = new Uint8Array(bw * bh * 12), index = new Uint32Array(bw * bh * 6);
		for (let by = 0; by < bh; by++) for (let bx = 0; bx < bw; bx++) {
			const x = bx * step, y = by * step, x2 = Math.min(T.w, x + step), y2 = Math.min(T.h, y + step);
			const c = V.cellRGB(y * T.w + x, true), blk = by * bw + bx, v0 = blk * 4;
			const cx = [x, x2, x, x2], cy = [y, y, y2, y2];
			for (let k = 0; k < 4; k++) {
				const o = (v0 + k) * 3;
				pos[o] = cx[k]; pos[o + 1] = HL(cx[k], cy[k]); pos[o + 2] = cy[k];
				col[o] = c[0]; col[o + 1] = c[1]; col[o + 2] = c[2];
			}
			const o6 = blk * 6;
			index[o6] = v0; index[o6 + 1] = v0 + 2; index[o6 + 2] = v0 + 1; index[o6 + 3] = v0 + 1; index[o6 + 4] = v0 + 2; index[o6 + 5] = v0 + 3;
		}
		const geo = new THREE.BufferGeometry();
		geo.setAttribute('position', new THREE.BufferAttribute(pos, 3)); geo.setAttribute('color', new THREE.BufferAttribute(col, 3, true));
		geo.setIndex(new THREE.BufferAttribute(index, 1));
		root.add(new THREE.Mesh(geo, new THREE.MeshLambertMaterial({ vertexColors: true, flatShading: true, side: THREE.DoubleSide })));
		// 水面：只有高过地形才可见——四角地形都不低于水位的格子跳过。
		if (S.show.water) {
			const wp = [];
			for (let y = 0; y < T.h; y += step) for (let x = 0; x < T.w; x += step) {
				const lv = T.water[y * T.w + x];
				if (isNaN(lv)) continue;
				const x2 = Math.min(T.w, x + step), y2 = Math.min(T.h, y + step);
				if (Math.min(HL(x, y), HL(x2, y), HL(x, y2), HL(x2, y2)) >= lv) continue;
				wp.push(x, lv, y, x, lv, y2, x2, lv, y, x2, lv, y, x, lv, y2, x2, lv, y2);
			}
			if (wp.length) root.add(mesh(wp, new THREE.MeshBasicMaterial({ color: 0x2f6fd6, transparent: true, opacity: 0.55, side: THREE.DoubleSide })));
		}
		// 路(用导出结果展开，所见即所得)
		let out = null;
		try { out = ME.exportRoadnet(m, T).output; } catch (e) { console.error(e); }
		const pillars = [];
		if (out) {
			const nodeById = new Map(out.nodes.map((n) => [n.id, n])), buckets = {};
			for (const road of out.roads) {
				const a = nodeById.get(road.from), b = nodeById.get(road.to);
				if (!a || !b) continue;
				const pts = [[a.x, a.z, a.y]].concat(road.controls.map((c) => [c[0], c[2], c[1]])).concat([[b.x, b.z, b.y]]);
				const bucket = buckets[road.kind] = buckets[road.kind] || { p: [], i: [] };
				ribbon(bucket, pts, road.lanes.reduce((s, v) => s + v, 0) * ME.LANE_WIDTH, road.controls.length > 0, road.kind, pillars, {});
			}
			for (const kind in buckets) root.add(mesh(buckets[kind].p, new THREE.MeshLambertMaterial({ color: KIND_COLORS[kind] || 0x555555, side: THREE.DoubleSide, transparent: kind === 'tunnel', opacity: kind === 'tunnel' ? 0.6 : 1 }), buckets[kind].i));
			// 地块：缩进后的矩形，放在地块自己的高度上(角点的z)，不是写死的0。
			for (const lot of out.lots) {
				const c = ME.insetCorners(lot.corners, lot.margin) || lot.corners, z = (lot.corners[0][2] || 0) + LOT_LIFT, p = [];
				for (const k of [0, 1, 2, 0, 2, 3]) p.push(c[k][0], z, c[k][1]);
				root.add(mesh(p, new THREE.MeshBasicMaterial({ color: new THREE.Color(V.areaColor(lot.area)), transparent: true, opacity: 0.5, side: THREE.DoubleSide })));
			}
		}
		// 预设：比地块高一点的同色薄片，同样跟着地块高度。
		for (const lot of m.lots) {
			if (!lot.presets || !lot.presets.length) continue;
			const rep = D.replays().get(lot.id); if (!rep) continue;
			const z = ME.lotZ(m, lot) + PRESET_LIFT;
			rep.steps.forEach((st, i) => {
				if (!st.placed) return;
				const q = V.quadWorld(rep.frame, st.placed), p = [];
				for (const k of [0, 1, 2, 0, 2, 3]) p.push(q[k][0], z, q[k][1]);
				root.add(mesh(p, new THREE.MeshBasicMaterial({ color: new THREE.Color(V.presetColor(lot.presets[i].modId)), side: THREE.DoubleSide })));
			});
		}
		// 绿化区：三角化后铺在地形上方一点，顶点高度取该处地形高度；轮廓画成线。
		for (const gr of m.greens || []) {
			if (gr.pts.length < 3 || ME.ringSelfIntersects(gr.pts)) continue;
			const tris = THREE.ShapeUtils.triangulateShape(gr.pts.map((p) => new THREE.Vector2(p[0], p[1])), []), p = [];
			for (const tri of tris) for (const k of tri) { const q = gr.pts[k]; p.push(q[0], T.sampleHeight(q[0], q[1]) + GREEN_LIFT, q[1]); }
			if (p.length) root.add(mesh(p, new THREE.MeshBasicMaterial({ color: 0x3fae5a, transparent: true, opacity: 0.55, side: THREE.DoubleSide, depthWrite: false })));
			const lp = [];
			for (let i = 0; i < gr.pts.length; i++) {
				const a = gr.pts[i], b = gr.pts[(i + 1) % gr.pts.length];
				lp.push(a[0], T.sampleHeight(a[0], a[1]) + GREEN_LIFT + 0.05, a[1], b[0], T.sampleHeight(b[0], b[1]) + GREEN_LIFT + 0.05, b[1]);
			}
			root.add(lines(lp, 0x7ee08f));
		}
		// 独立线路：和路同一套(按导出的段画成带子)，颜色按route id；节点画一根到地面的竖线。隧道半透明。
		const ctx = UI.ctxHeight(), tb = new Map();
		for (const c of m.transit.conns) {
			const a = ME.tNodeOf(m, c.a), b = ME.tNodeOf(m, c.b);
			if (!a || !b) continue;
			const key = ME.routeColor(c.routeId) + (c.type === 'tunnel' ? 't' : '');
			if (!tb.has(key)) tb.set(key, { p: [], i: [] });
			let start = [a.x, a.z || 0, a.y];
			const state = {};
			for (const pc of ME.tConnPieces(m, c, ctx)) {
				const pts = [start].concat(pc.controls.map((k) => [k[0], k[2], k[1]])).concat([[pc.x, pc.z, pc.y]]);
				ribbon(tb.get(key), pts, V.TRANSIT_WIDTH, pc.controls.length > 0, pc.kind, pillars, state);
				start = [pc.x, pc.z, pc.y];
			}
		}
		for (const [key, b] of tb) {
			const tunnel = key.endsWith('t');
			root.add(mesh(b.p, new THREE.MeshLambertMaterial({ color: new THREE.Color(tunnel ? key.slice(0, -1) : key), side: THREE.DoubleSide, transparent: tunnel, opacity: tunnel ? 0.6 : 1 }), b.i));
		}
		if (pillars.length) root.add(lines(pillars, 0xaaaaaa));
		const stakes = [];
		for (const n of m.transit.nodes) stakes.push(n.x, T.sampleHeight(n.x, n.y), n.y, n.x, (n.z || 0) + 0.05, n.y);
		if (stakes.length) root.add(lines(stakes, 0xffe9a8));
		S.dirty.d3 = false;
	}
	V3.render = function () {
		if (!r3) return;
		let rebuilt = false;
		if (S.dirty.d3) { build(); rebuilt = true; }
		const c = r3.cam, dom = r3.renderer.domElement;
		const key = [c.yaw, c.pitch, c.dist, c.target.x, c.target.y, c.target.z, dom.width, dom.height].join(',');
		if (!rebuilt && key === r3.lastKey) return;
		r3.lastKey = key;
		r3.camera.position.set(c.target.x + Math.sin(c.yaw) * Math.cos(c.pitch) * c.dist, c.target.y + Math.sin(c.pitch) * c.dist, c.target.z + Math.cos(c.yaw) * Math.cos(c.pitch) * c.dist);
		r3.camera.lookAt(c.target);
		r3.renderer.render(r3.scene, r3.camera);
	};
})();
