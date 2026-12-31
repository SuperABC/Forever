// 地形模式：笔刷(刷地形/刷水/抬高/降低/抹平/平滑) + 一键整理(平滑高度/平滑类型)。数据和笔刷算法在 core/terrain.js。
// 每种笔刷各存一份参数，切换笔刷不会互相覆盖。显示开关(等高线/水面/可建设视图/CPU渲染)在顶栏。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S, clamp = UI.clamp;
	const HEIGHT_OPS = ['raise', 'lower', 'flatten', 'smooth'];
	const OPS = [['paint', '刷地形'], ['water', '刷水'], ['raise', '抬高'], ['lower', '降低'], ['flatten', '抹平到'], ['smooth', '平滑']];
	const BUILTIN = ['plain', 'terrain_mountain', 'terrain_ocean', 'terrain_river', 'terrain_beach'];
	const T = {
		op: 'paint',
		brushes: {
			paint: { radius: 6, terrain: 'terrain_mountain' },
			water: { radius: 6, level: ME.SEA_LEVEL, erase: false },
			raise: { radius: 6, strength: 0.5, lockTerrain: false, allowFlat: true },
			lower: { radius: 6, strength: 0.5, lockTerrain: false, allowFlat: true },
			flatten: { radius: 6, strength: 0.5, target: 0, lockTerrain: false, allowFlat: true },
			smooth: { radius: 6, strength: 0.5, lockTerrain: false, allowFlat: true },
		},
		cleanup: { width: 4, passes: 1 },
	};
	const brush = () => T.brushes[T.op];
	const rgbHex = (c) => '#' + c.map((v) => clamp(Math.round(v), 0, 255).toString(16).padStart(2, '0')).join('');
	const hexRgb = (h) => [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)];

	function apply(w, only) {
		const B = brush();
		const changed = S.terrain.brush(T.op, w[0], w[1], B.radius, { terrain: B.terrain, strength: B.strength, target: B.target, level: B.level, erase: B.erase, only, allowFlat: B.allowFlat });
		if (changed && S.terrain.stroke) UI.terrainCellsChanged(Array.from(S.terrain.stroke.before.keys()));
	}
	// 一键整理：整张地图一次操作，进撤销栈。
	function cleanup(kind) {
		const terr = S.terrain;
		UI.syncTerrainLock();
		terr.beginStroke();
		const n = kind === 'height' ? terr.relaxFlatBoundary(T.cleanup.width) : terr.smoothTypes(T.cleanup.passes);
		if (terr.stroke && terr.stroke.before.size) UI.terrainCellsChanged(Array.from(terr.stroke.before.keys()));
		const a = terr.endStroke();
		if (a) UI.pushAction(Object.assign({ kind: 't' }, a));
		UI.say(n ? (kind === 'height' ? `已平滑高度：改了 ${n} 个格点` : `已平滑类型：改了 ${n} 个格子`) : (kind === 'height' ? '没有需要平滑的高度(没有平原，或边界已经平缓)' : '没有需要平滑的类型'));
	}

	UI.tools.terrain = {
		stateKey: () => JSON.stringify(T) + S.terrain.palette.length,
		down(w, e) {
			UI.syncTerrainLock();
			S.terrain.beginStroke();
			// 限定地形：按下时笔刷中心所在格的地形，整次笔画都只改这个地形的格子。
			let only;
			const B = brush();
			if (B.lockTerrain && HEIGHT_OPS.includes(T.op)) {
				const x = Math.floor(w[0]), y = Math.floor(w[1]);
				if (S.terrain.inside(x, y)) only = S.terrain.idx[y * S.terrain.w + x];
			}
			apply(w, only);
			UI.startDrag(e, {
				type: 'brush',
				move(p) { apply(p, only); },
				up() {
					const a = S.terrain.endStroke();
					if (a) UI.pushAction(Object.assign({ kind: 't' }, a));
					S.dirty.base = true;   // 松手后把等高线补算到最终状态
				},
			});
		},
		key(e) {
			if (e.key === '[') { brush().radius = Math.max(1, brush().radius - 1); UI.refreshPanels(true); return true; }
			if (e.key === ']') { brush().radius += 1; UI.refreshPanels(true); return true; }
			return false;
		},
		overlay(g, m) {
			if (!m) return;
			const [sx, sy] = UI.toScreen(m[0], m[1]);
			g.strokeStyle = '#fff'; g.lineWidth = 1.5; g.beginPath(); g.arc(sx, sy, brush().radius * S.view.scale, 0, Math.PI * 2); g.stroke();
		},
		left(box) {
			const B = brush(), again = () => UI.refreshPanels(true);
			box.append(UI.tips('terrain', [
				'按住左键拖动 = 刷。[ ] 调整当前笔刷半径。',
				'plain 是平原。高度不为0的平原也能建，只要地块下面一片是同一个高度(用"抹平到")。',
				'水可以放在任意格子(包括岸边的平原格，否则水面和地面之间会露缝)。',
				'建了地块的格子被锁定：任何笔刷和一键整理都不会改它们的高度。',
			]));
			box.append(UI.h('笔刷'));
			box.append(UI.tabs(...OPS.map(([id, text]) => UI.btn(text, () => { T.op = id; again(); UI.redraw(); }, T.op === id))));
			const radius = UI.num(B.radius, (v) => { B.radius = Math.max(0.5, v || 1); UI.redraw(); }, { min: 1, step: 1 });
			radius.addEventListener('input', () => { const v = parseFloat(radius.value); if (v > 0) { B.radius = Math.max(0.5, v); UI.redraw(); } });
			box.append(UI.row('半径', radius, UI.hint('[ ] 调整')));
			const lockRows = () => UI.el('div', { class: 'checks' },
				UI.check('允许改平地', B.allowFlat, (v) => { B.allowFlat = v; }, { title: '勾选=plain 格的高度也能改；取消=只改非平原格' }),
				UI.check('限定地形', B.lockTerrain, (v) => { B.lockTerrain = v; }, { title: '按下鼠标时笔刷中心在哪个地形上，这一笔就只改这个地形的格子' }));
			if (T.op === 'paint') {
				box.append(UI.row('地形', UI.text(B.terrain, (v) => { B.terrain = v || 'plain'; again(); })));
				box.append(UI.row('颜色', UI.el('input', { type: 'color', value: rgbHex(ME.colorOf(B.terrain, S.colors)), onchange: (e) => { S.colors[B.terrain] = hexRgb(e.target.value); UI.view.repaintTerrain(); again(); } })));
				box.append(UI.h('已用字符串'));
				const names = Array.from(new Set(BUILTIN.concat(S.terrain.palette)));
				box.append(UI.el('div', { class: 'chips' }, ...names.map((n) => {
					const c = ME.colorOf(n, S.colors);
					return UI.el('span', { class: 'chip' + (B.terrain === n ? ' on' : ''), onclick: () => { B.terrain = n; again(); } }, UI.swatch(`rgb(${c[0]},${c[1]},${c[2]})`), n);
				})));
			} else if (T.op === 'water') {
				box.append(UI.row('水位', UI.num(B.level, (v) => { B.level = isNaN(v) ? ME.SEA_LEVEL : v; }, { step: 0.1 })));
				box.append(UI.el('div', { class: 'checks' }, UI.check('擦除', B.erase, (v) => { B.erase = v; })));
			} else if (T.op === 'flatten') {
				box.append(UI.row('目标高度', UI.num(B.target, (v) => { B.target = v || 0; }, { step: 0.5 })));
				box.append(UI.row('强度', UI.num(B.strength, (v) => { B.strength = clamp(v || 0.5, 0.05, 1); }, { step: 0.1, min: 0.05, max: 1 })));
				box.append(lockRows());
			} else {
				box.append(UI.row('强度', UI.num(B.strength, (v) => { B.strength = Math.max(0.05, v || 0.5); }, { step: 0.1, min: 0.05 })));
				box.append(lockRows());
			}
			box.append(UI.h('一键整理(整张地图，可撤销)'));
			box.append(UI.row('缓降宽度', UI.num(T.cleanup.width, (v) => { T.cleanup.width = Math.max(1, Math.round(v) || 4); again(); }, { min: 1, step: 1 }), UI.hint('格')));
			box.append(UI.btn('一键平滑高度', () => cleanup('height'), false, { title: '所有平原的边界：非平原格点的高度按到平原的距离缓降，消除交界处"三高一低"的格子' }));
			box.append(UI.row('遍数', UI.num(T.cleanup.passes, (v) => { T.cleanup.passes = Math.max(1, Math.round(v) || 1); again(); }, { min: 1, step: 1 })));
			box.append(UI.btn('一键平滑类型', () => cleanup('types'), false, { title: '众数滤波：去掉1格宽的毛刺和突角' }));
		},
		right(box) {
			box.append(UI.h('地形'));
			box.append(UI.row('尺寸', UI.el('span', null, `${S.terrain.w} × ${S.terrain.h} 格(${S.terrain.w * 10}m × ${S.terrain.h * 10}m)`)));
			box.append(UI.row('地形种类', UI.el('span', null, String(S.terrain.palette.length))));
			box.append(UI.hint('鼠标所在位置的地形、高度、水位显示在左下角状态栏。'));
		},
	};
})();
