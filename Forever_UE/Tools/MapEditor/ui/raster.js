// CPU光栅化(顶栏"CPU渲染"开关)：路、地块、绿化这些实心图形自己在CPU上抗锯齿填充，再整张贴到画布上。
// 为什么要有它：部分显卡/缩放下，canvas2D 的粗描边和相邻填充在近似水平的斜边上会掉像素，露出一格格底图；软件光栅不受影响。
// 代价是慢，所以只在要素层失效时光栅化一次(见 view2d.js)，鼠标移动不会触发。
// 坐标一律是设备像素(调用方自己乘 devicePixelRatio)。
(function () {
	'use strict';
	const UI = window.UI;
	const R = UI.raster = { w: 0, h: 0, buf: null, canvas: document.createElement('canvas'), image: null };

	R.begin = function (w, h) {
		if (R.w !== w || R.h !== h || !R.buf) { R.w = w; R.h = h; R.buf = new Float32Array(w * h * 4); R.canvas.width = w; R.canvas.height = h; R.image = null; }
		else R.buf.fill(0);
	};
	const colorCache = new Map();
	function rgba(c) {
		let v = colorCache.get(c);
		if (!v) {
			const h = c.replace('#', '');
			v = [parseInt(h.substr(0, 2), 16), parseInt(h.substr(2, 2), 16), parseInt(h.substr(4, 2), 16), h.length >= 8 ? parseInt(h.substr(6, 2), 16) / 255 : 1];
			colorCache.set(c, v);
		}
		return v;
	}
	// pts: 多边形(非零环绕)；4x纵向子采样 + 横向精确区间覆盖。color 是 #rrggbb 或 #rrggbbaa。
	R.fill = function (pts, color) {
		if (pts.length < 3) return;
		const W = R.w, H = R.h, buf = R.buf;
		const [cr, cg, cb, ca] = rgba(color);
		let y0 = Infinity, y1 = -Infinity, bx0 = Infinity, bx1 = -Infinity;
		for (const p of pts) { if (p[1] < y0) y0 = p[1]; if (p[1] > y1) y1 = p[1]; if (p[0] < bx0) bx0 = p[0]; if (p[0] > bx1) bx1 = p[0]; }
		if (y1 < 0 || y0 > H || bx1 < 0 || bx0 > W) return;
		const ys = Math.max(0, Math.floor(y0)), ye = Math.min(H - 1, Math.ceil(y1));
		const SUB = 4, cov = new Float32Array(W + 1), xs_ = [];
		for (let y = ys; y <= ye; y++) {
			let xmin = Infinity, xmax = -Infinity;
			cov.fill(0);
			for (let s = 0; s < SUB; s++) {
				const sy = y + (s + 0.5) / SUB;
				xs_.length = 0;
				for (let i = 0; i < pts.length; i++) {
					const a = pts[i], b = pts[(i + 1) % pts.length];
					if ((a[1] <= sy) === (b[1] <= sy)) continue;
					xs_.push([a[0] + (sy - a[1]) * (b[0] - a[0]) / (b[1] - a[1]), b[1] > a[1] ? 1 : -1]);
				}
				if (xs_.length < 2) continue;
				xs_.sort((m, n) => m[0] - n[0]);
				let wind = 0;
				for (let i = 0; i < xs_.length - 1; i++) {
					wind += xs_[i][1];
					if (wind === 0) continue;
					const xa = Math.max(0, xs_[i][0]), xb = Math.min(W, xs_[i + 1][0]);
					if (xb <= xa) continue;
					if (xa < xmin) xmin = xa;
					if (xb > xmax) xmax = xb;
					const ia = Math.floor(xa), ib = Math.floor(xb);
					if (ia === ib) cov[ia] += (xb - xa) / SUB;
					else {
						cov[ia] += (ia + 1 - xa) / SUB;
						for (let x = ia + 1; x < ib; x++) cov[x] += 1 / SUB;
						if (ib < W) cov[ib] += (xb - ib) / SUB;
					}
				}
			}
			if (xmin > xmax) continue;
			const xs = Math.max(0, Math.floor(xmin)), xe = Math.min(W - 1, Math.ceil(xmax));
			for (let x = xs; x <= xe; x++) {
				const c = cov[x]; if (c <= 0) continue;
				const a = Math.min(1, c) * ca, o = (y * W + x) * 4, inv = 1 - a;
				buf[o] = buf[o] * inv + cr * a; buf[o + 1] = buf[o + 1] * inv + cg * a; buf[o + 2] = buf[o + 2] * inv + cb * a; buf[o + 3] = buf[o + 3] * inv + a;
			}
		}
	};
	// 把缓冲贴到目标画布(g 的变换会被临时重置成单位阵)。
	R.flush = function (g) {
		const W = R.w, H = R.h, buf = R.buf, rg = R.canvas.getContext('2d');
		if (!R.image) R.image = rg.createImageData(W, H);
		const d = R.image.data;
		for (let i = 0, n = W * H; i < n; i++) {
			const o = i * 4, a = buf[o + 3];
			if (a <= 0) { d[o] = d[o + 1] = d[o + 2] = d[o + 3] = 0; continue; }
			d[o] = Math.min(255, buf[o] / a); d[o + 1] = Math.min(255, buf[o + 1] / a); d[o + 2] = Math.min(255, buf[o + 2] / a); d[o + 3] = Math.min(255, a * 255 + 0.5);
		}
		rg.putImageData(R.image, 0, 0);
		g.save(); g.setTransform(1, 0, 0, 1, 0, 0); g.imageSmoothingEnabled = false; g.drawImage(R.canvas, 0, 0); g.restore();
	};
	// 折线 → 两侧各偏半宽的多边形(转角取平均法线，斜接限制2倍)。
	R.band = function (pts0, width) {
		const pts = [];
		for (const s of pts0) if (!pts.length || Math.hypot(s[0] - pts[pts.length - 1][0], s[1] - pts[pts.length - 1][1]) > 1e-3) pts.push(s);
		if (pts.length < 2) return null;
		const half = width / 2, left = [], right = [];
		const norm = (a, b) => { const dx = b[0] - a[0], dy = b[1] - a[1], l = Math.hypot(dx, dy) || 1; return [-dy / l, dx / l]; };
		for (let i = 0; i < pts.length; i++) {
			const n0 = i > 0 ? norm(pts[i - 1], pts[i]) : norm(pts[0], pts[1]);
			const n1 = i + 1 < pts.length ? norm(pts[i], pts[i + 1]) : n0;
			let nx = n0[0] + n1[0], ny = n0[1] + n1[1];
			const nl = Math.hypot(nx, ny);
			if (nl < 1e-6) { nx = n0[0]; ny = n0[1]; } else { nx /= nl; ny /= nl; }
			const k = half / Math.max(0.5, nx * n0[0] + ny * n0[1]);
			left.push([pts[i][0] + nx * k, pts[i][1] + ny * k]);
			right.push([pts[i][0] - nx * k, pts[i][1] - ny * k]);
		}
		return left.concat(right.reverse());
	};
	// 一条带宽度的折线；dash=[画,空](设备像素)时切成虚线。
	R.line = function (pts, width, color, dash) {
		if (pts.length < 2) return;
		if (!dash) { const b = R.band(pts, width); if (b) R.fill(b, color); return; }
		let acc = 0, cur = [pts[0]], on = true;
		for (let i = 1; i < pts.length; i++) {
			const a = pts[i - 1], b = pts[i], len = Math.hypot(b[0] - a[0], b[1] - a[1]);
			let pos = 0;
			while (pos < len) {
				const lim = on ? dash[0] : dash[1], take = Math.min(len - pos, lim - acc);
				pos += take; acc += take;
				const p = [a[0] + (b[0] - a[0]) * pos / len, a[1] + (b[1] - a[1]) * pos / len];
				if (on) cur.push(p);
				if (acc >= lim - 1e-9) { if (on) { const bb = R.band(cur, width); if (bb) R.fill(bb, color); } on = !on; acc = 0; cur = [p]; }
			}
		}
		if (on && cur.length > 1) { const bb = R.band(cur, width); if (bb) R.fill(bb, color); }
	};
	// 闭合多边形的轮廓(每条边一条带，两端各伸出半个线宽把转角补满)。
	R.outline = function (pts, color, w) {
		for (let i = 0; i < pts.length; i++) {
			const a = pts[i], b = pts[(i + 1) % pts.length], l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, e = w / 2;
			const ux = (b[0] - a[0]) / l * e, uy = (b[1] - a[1]) / l * e;
			const band = R.band([[a[0] - ux, a[1] - uy], [b[0] + ux, b[1] + uy]], w);
			if (band) R.fill(band, color);
		}
	};
})();
