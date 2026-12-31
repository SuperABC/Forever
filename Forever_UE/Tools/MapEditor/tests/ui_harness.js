// 界面自测用的小工具(只在 make_bundle.js --test 打出来的预览页里有)：用合成的鼠标/键盘事件驱动编辑器。
// 坐标都是地图单位。window.T.errs 收集页面里的报错。
(function () {
	'use strict';
	const T = window.T = { errs: [] };
	window.addEventListener('error', (e) => T.errs.push(String(e.message)));
	const origErr = console.error;
	console.error = (...a) => { T.errs.push(a.map((x) => (x && x.stack) || String(x)).join(' ').slice(0, 400)); origErr(...a); };
	T.ev = function (type, wx, wy, o) {
		const c = document.getElementById('center'), r = c.getBoundingClientRect(), [sx, sy] = UI.toScreen(wx, wy);
		const e = new MouseEvent(type, Object.assign({ clientX: r.left + sx, clientY: r.top + sy, button: 0, bubbles: true, cancelable: true, detail: 1 }, o || {}));
		(type === 'mousedown' || type === 'dblclick' ? c : window).dispatchEvent(e);
	};
	T.move = (wx, wy, o) => T.ev('mousemove', wx, wy, o);
	T.click = (wx, wy, o) => { T.ev('mousemove', wx, wy, o); T.ev('mousedown', wx, wy, o); T.ev('mouseup', wx, wy, o); };
	T.alt = (wx, wy) => T.click(wx, wy, { altKey: true });
	T.rclick = (wx, wy) => T.click(wx, wy, { button: 2 });
	T.dbl = (wx, wy) => { T.click(wx, wy); T.ev('mousemove', wx, wy); T.ev('mousedown', wx, wy, { detail: 2 }); T.ev('mouseup', wx, wy, { detail: 2 }); T.ev('dblclick', wx, wy, { detail: 2 }); };
	T.drag = function (x0, y0, x1, y1, o) {
		T.ev('mousemove', x0, y0, o); T.ev('mousedown', x0, y0, o);
		for (let i = 1; i <= 8; i++) T.ev('mousemove', x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8, o);
		T.ev('mouseup', x1, y1, o);
	};
	T.key = (key, o) => window.dispatchEvent(new KeyboardEvent('keydown', Object.assign({ key, bubbles: true }, o || {})));
	T.tick = () => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));
	// 把(x,y)放到画布中间，缩放到 scale 像素/格
	T.at = function (x, y, scale) {
		const [w, h] = UI.centerSize();
		UI.S.view.scale = scale || 10; UI.S.view.ox = w / 2 - x * UI.S.view.scale; UI.S.view.oy = h / 2 - y * UI.S.view.scale;
		UI.viewChanged();
	};
	T.sel = () => JSON.stringify(UI.S.sel);
	T.panelText = (id) => document.getElementById(id || 'rightBody').innerText.replace(/\s+/g, ' ').slice(0, 600);
})();
