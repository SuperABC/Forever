// 面板：DOM小工具、顶栏(文件/撤销/视图/显示开关/警告数)、模式标签、左栏(当前模式新建用的参数)、右栏(选中元素属性/列表)、警告列表。
// 左右栏不是每次改动都整块重建：内容签名(模式+选中+模型修订号+工具自己的状态)没变就不动，输入框不会在你打字时被销毁。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, $ = UI.$, clamp = UI.clamp;

	// ======================= DOM 小工具 =======================
	const el = UI.el = function (tag, props, ...kids) {
		const e = document.createElement(tag);
		for (const k in (props || {})) {
			const v = props[k];
			if (k === 'class') e.className = v;
			else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
			else if (k === 'value') e.value = v;
			else if (v === null || v === undefined || v === false) continue;   // null/false=不设这个属性
			else if (k === 'checked') e.checked = !!v;
			else if (k === 'disabled') e.disabled = !!v;
			else e.setAttribute(k, v);
		}
		for (const kid of kids.flat()) if (kid !== null && kid !== undefined && kid !== false) e.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
		return e;
	};
	UI.row = (text, ...inputs) => el('div', { class: 'row' }, el('label', null, text), ...inputs);
	UI.h = (text, ...extra) => el('h4', null, text, ...extra);
	UI.hint = (text) => el('div', { class: 'hint' }, text);
	UI.num = function (value, onchange, attrs) {
		const i = el('input', Object.assign({ type: 'number', value }, attrs || {}));
		i.addEventListener('change', () => onchange(i.value === '' ? NaN : parseFloat(i.value), i));
		return i;
	};
	UI.text = function (value, onchange, attrs) {
		const i = el('input', Object.assign({ type: 'text', value: value === undefined || value === null ? '' : value }, attrs || {}));
		i.addEventListener('change', () => onchange(i.value.trim(), i));
		return i;
	};
	UI.sel = function (options, value, onchange, attrs) {
		const s = el('select', attrs || null);
		for (const [v, text] of options) { const o = el('option', { value: v }, text); if (String(v) === String(value)) o.selected = true; s.append(o); }
		s.addEventListener('change', () => onchange(s.value));
		return s;
	};
	UI.btn = (text, onclick, on, attrs) => el('button', Object.assign({ class: on ? 'on' : '', onclick }, attrs || {}), text);
	// 复选框 + 文字(整块可点)
	UI.check = function (text, checked, onchange, attrs) {
		const box = el('input', Object.assign({ type: 'checkbox', checked: !!checked }, attrs || {}));
		box.addEventListener('change', () => onchange(box.checked));
		return el('label', { class: 'check' + (attrs && attrs.disabled ? ' off' : ''), title: (attrs && attrs.title) || null }, box, text);
	};
	UI.tabs = (...buttons) => el('div', { class: 'tabs' }, ...buttons);
	// 可折叠的"操作提示"：每个模式顶部一段，折叠状态记在浏览器里。
	UI.tips = function (key, lines) {
		const d = el('details', { class: 'tips' }, el('summary', null, '操作提示'), ...lines.map((t) => el('div', null, t)));
		d.open = UI.lsGet('me_tips_' + key, '1') === '1';
		d.addEventListener('toggle', () => UI.lsSet('me_tips_' + key, d.open ? '1' : '0'));
		return d;
	};
	// 可点的列表项(线路列表、警告等)
	UI.item = (kids, onclick, on, attrs) => el('div', Object.assign({ class: 'item' + (on ? ' on' : ''), onclick }, attrs || {}), ...[].concat(kids));
	UI.swatch = (color) => el('i', { class: 'swatch', style: 'background:' + color });

	// 车道编辑：行车道组合下拉 + 左/右停车、左/右人行道四个复选框。onChange(新的lanes数组)。
	UI.lanesEditor = function (lanes, onChange) {
		const f = ME.laneFlags(lanes), idx = ME.driveComboIndex(lanes);
		const set = (patch) => onChange(ME.lanesFromFlags(Object.assign({}, f, patch)));
		const options = ME.DRIVE_COMBOS.map((c, i) => [i, c.name]);
		if (idx < 0) options.unshift([-1, '自定义']);
		return el('div', { class: 'lanes' },
			UI.row('行车道', UI.sel(options, idx, (v) => { const c = ME.DRIVE_COMBOS[parseInt(v, 10)]; if (c) set({ right: c.right, left: c.left }); })),
			// 停车一行、人行道一行，左右对齐成两列。
			UI.row('停车道',
				UI.check('左', f.parkLeft, (v) => set({ parkLeft: v }), { disabled: f.left === 0, title: '左侧停车道(这一侧没有行车道时不能有)' }),
				UI.check('右', f.parkRight, (v) => set({ parkRight: v }), { disabled: f.right === 0, title: '右侧停车道(这一侧没有行车道时不能有)' })),
			UI.row('人行道',
				UI.check('左', f.walkLeft, (v) => set({ walkLeft: v }), { title: '左侧人行道' }),
				UI.check('右', f.walkRight, (v) => set({ walkRight: v }), { title: '右侧人行道' })),
			UI.hint('左/右按道路从起点走向终点时的左手/右手边算；右侧车道的通行方向是 起点→终点。'));
	};

	// ======================= 顶栏 / 模式标签 =======================
	const CONTOUR_STEPS = [[0.25, '0.25'], [0.5, '0.5'], [1, '1'], [2, '2'], [5, '5'], [10, '10']];
	UI.renderTop = function () {
		const top = $('top'), sh = S.show, sep = () => el('span', { class: 'sep' });
		const toggle = (text, key, after, tip) => UI.btn(text, () => { sh[key] = !sh[key]; if (after) after(); UI.renderTop(); }, sh[key], { title: tip || null });
		top.replaceChildren(
			el('span', { class: 'group' }, UI.btn('新建', UI.doNew)),
			sep(),
			el('span', { class: 'group' }, el('span', { class: 'glabel' }, '地形'), UI.btn('打开', UI.doOpenTerrain), UI.btn('保存', () => UI.doSaveTerrain(false)), UI.btn('另存', () => UI.doSaveTerrain(true))),
			el('span', { class: 'group' }, el('span', { class: 'glabel' }, '路网'), UI.btn('打开', UI.doOpenRoadnet), UI.btn('保存', () => UI.doSaveRoadnet(false), false, { title: 'Ctrl+S = 地形和路网一起保存' }), UI.btn('另存', () => UI.doSaveRoadnet(true))),
			sep(),
			el('span', { class: 'group' }, UI.btn('撤销', UI.undo, false, { disabled: !UI.hist.undo.length, title: 'Ctrl+Z' }), UI.btn('重做', UI.redo, false, { disabled: !UI.hist.redo.length, title: 'Ctrl+Shift+Z / Ctrl+Y' })),
			sep(),
			el('span', { class: 'group' }, UI.btn('2D', () => UI.setMode3d(false), !S.mode3d), UI.btn('3D', () => UI.setMode3d(true), S.mode3d), UI.btn('适应窗口', UI.fitView)),
			sep(),
			el('span', { class: 'group' }, el('span', { class: 'glabel' }, '显示'),
				toggle('等高线', 'contour', () => { S.dirty.base = true; }),
				UI.sel(CONTOUR_STEPS, sh.contourStep, (v) => { sh.contourStep = parseFloat(v); S.dirty.base = true; }, { title: '等高线间距(element，1=10m)；每5条一条加粗的主等高线' }),
				toggle('水面', 'water', () => UI.view.repaintTerrain()),
				toggle('可建设视图', 'build', () => UI.view.repaintTerrain(), '底图改成 绿=可建设 / 红=不可建设，叠加高度渐变；只影响2D显示'),
				toggle('CPU渲染', 'cpu', () => { UI.lsSet('me_cpuRender', sh.cpu ? '1' : '0'); S.dirty.scene = true; }, '路和地块在CPU上抗锯齿填充：没有显卡在斜边上掉像素的问题，但重画慢一些')),
			sep(),
			el('span', { class: 'warncount' + (S.warnings.length ? ' has' : ''), onclick: () => { setWarnOpen(true); $('warnBox').scrollIntoView({ block: 'nearest' }); } }, S.warnings.length ? `⚠ ${S.warnings.length} 条警告` : '无警告'),
			el('span', { class: 'mapsize' }, `${S.terrain.w}×${S.terrain.h}`),
		);
	};
	UI.renderTabs = function () {
		$('tabs').replaceChildren(...UI.TOOL_ORDER.map(([id, text], i) => UI.btn(text, () => UI.setTool(id), S.tool === id, { title: '快捷键 ' + (i + 1) })));
	};

	// ======================= 左栏 / 右栏 =======================
	let pending = false, force = false, lastKey = '';
	function panelKey() {
		const tool = UI.tool();
		return [S.tool, JSON.stringify(S.sel), ME.revision(), UI.hist.undo.length, UI.hist.redo.length, S.terrain.w, tool && tool.stateKey ? tool.stateKey() : ''].join('|');
	}
	function build(target, fn) {
		const top = target.scrollTop, box = el('div');
		try { fn(box); } catch (e) { console.error(e); box.append(el('div', { class: 'warn' }, '面板出错：' + e.message)); }
		target.replaceChildren(...box.childNodes);
		target.scrollTop = top;
	}
	function renderPanels() {
		pending = false;
		const key = panelKey();
		if (!force && key === lastKey) return;
		force = false; lastKey = key;
		const tool = UI.tool();
		build($('leftBody'), (box) => { if (tool && tool.left) tool.left(box); });
		build($('rightBody'), (box) => { if (tool && tool.right) tool.right(box); });
		UI.renderTop();
	}
	// 安排一次面板刷新(同一帧内多次调用只刷一次)。always=true：工具自己的选项变了，即使签名没变也重建。
	UI.refreshPanels = function (always) {
		if (always) force = true;
		if (pending) return;
		pending = true;
		Promise.resolve().then(renderPanels);
	};

	// ======================= 警告 =======================
	const WARN_LIMIT = 300;
	let warnOpen = UI.lsGet('me_warnOpen', '1') === '1';
	function setWarnOpen(v) { warnOpen = v; UI.lsSet('me_warnOpen', v ? '1' : '0'); UI.refreshWarnings(); }
	UI.refreshWarnings = function () {
		const list = S.warnings;
		$('warnHead').replaceChildren(el('span', null, (warnOpen ? '▾ ' : '▸ ') + `检查(${list.length})`), el('span', { class: 'hint' }, list.length ? '点一条 = 定位到出问题的元素' : '没有问题'));
		$('warnHead').onclick = () => setWarnOpen(!warnOpen);
		const box = $('warnList');
		box.style.display = warnOpen && list.length ? 'block' : 'none';
		box.replaceChildren(...list.slice(0, WARN_LIMIT).map((w) => {
			const can = (w.refs && w.refs.length) || w.at;
			return el('div', { class: 'warn' + (can ? ' link' : ''), title: can ? '点击定位' : null, onclick: can ? () => UI.jumpTo(w.refs, w.at) : null }, String(w));
		}));
		if (list.length > WARN_LIMIT) box.append(UI.hint(`还有 ${list.length - WARN_LIMIT} 条没有列出`));
		UI.renderTop();
	};

	// ======================= 布局：两侧栏可拖宽 =======================
	function resizer(barId, panelId, key, def, min, max, sign) {
		const bar = $(barId), panel = $(panelId);
		const apply = (w, save) => {
			w = clamp(Math.round(w), min, Math.min(max, Math.max(min, window.innerWidth - 500)));
			panel.style.width = w + 'px';
			UI.view.resize(); UI.view3d.resize();
			if (save) UI.lsSet(key, w);
		};
		const saved = parseInt(UI.lsGet(key, def), 10);
		panel.style.width = clamp(saved >= min ? saved : def, min, max) + 'px';
		let active = false;
		bar.addEventListener('mousedown', (e) => { if (e.button !== 0) return; active = true; bar.classList.add('on'); e.preventDefault(); });
		window.addEventListener('mousemove', (e) => {
			if (!active) return;
			const r = panel.getBoundingClientRect();
			apply(sign > 0 ? e.clientX - r.left : r.right - e.clientX, false);
		});
		window.addEventListener('mouseup', () => { if (!active) return; active = false; bar.classList.remove('on'); apply(panel.getBoundingClientRect().width, true); });
		bar.addEventListener('dblclick', () => apply(def, true));
	}
	UI.initPanels = function () {
		resizer('leftResizer', 'left', 'me_leftW', 260, 180, 600, 1);
		resizer('rightResizer', 'right', 'me_rightW', 300, 220, 640, -1);
		UI.renderTop(); UI.renderTabs(); UI.refreshWarnings();
	};
})();
