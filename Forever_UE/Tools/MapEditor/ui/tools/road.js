// 路网模式：画路(共用 net.js)、选中节点/道路后的属性(车道、红绿灯、行道树/路灯...)。
(function () {
	'use strict';
	const ME = window.ME, UI = window.UI, S = UI.S;
	const ROAD_TYPES = UI.ROAD_TYPES = [['ground', '平地'], ['hug', '路面贴合地形'], ['fit', '地形贴合路面'], ['mouth', '隧道口'], ['tunnel', '隧道'], ['bridge', '桥']];
	const TYPE_HINTS = {
		ground: '平地：路面取节点高度，要贴着地形',
		hug: '路面贴合地形：路面高度跟着地形起伏',
		fit: '地形贴合路面：路面取节点高度，游戏里把地形削平/填平到路面',
		mouth: '隧道口：用平地的路面，但给地形开口',
		tunnel: '隧道：高度取节点，不动地形',
		bridge: '桥：高度取节点，沿线放桥墩',
	};
	// 新建路的默认值(左栏)。画的过程中改这些，立即作用于正在画的这条路。
	const O = {
		shape: 'line', type: 'ground', asset: ME.DEFAULT_ASSET, lanes: [1, 0, 1, 1, 0, 1], z: 0, zTerrain: false, name: '',
		snapNode: true, snapSeg: true, snapEdge: true, snapLot: true, snapAngle: true,
		tree: 'default', lamp: 'default', treeFitOnly: true, lampFitOnly: true, treeSaved: null, lampSaved: null,
	};
	// 行道树/路灯的"仅贴合路面"：平地/贴合类型才有内容；换成隧道口/隧道/桥时自动置空(记住原内容)，换回来复原。
	const isFitType = (type) => type === 'ground' || type === 'hug' || type === 'fit';
	function applyFitOnly() {
		for (const [key, fitKey, savedKey] of [['tree', 'treeFitOnly', 'treeSaved'], ['lamp', 'lampFitOnly', 'lampSaved']]) {
			if (O[fitKey] && !isFitType(O.type)) { if (O[savedKey] === null) O[savedKey] = O[key]; O[key] = ''; }
			else if (O[savedKey] !== null) { O[key] = O[savedKey]; O[savedKey] = null; }
		}
	}
	const nodeOf = (id) => ME.nodeOf(S.model, id), roadOf = (id) => ME.roadOf(S.model, id);

	const tool = UI.tools.road = UI.makeNetTool({
		kinds: { node: 'node', nodes: 'nodes', seg: 'road' }, segKey: 'road', opts: O, names: { node: '路口', seg: '道路' },
		net: () => S.model, netOf: (m) => m, nodeOf, segOf: roadOf,
		add(m, spec, ctx) {
			const r = ME.addRoad(m, Object.assign(spec, { type: O.type, asset: O.asset || ME.DEFAULT_ASSET, lanes: O.lanes, name: O.name, tree: O.tree, lamp: O.lamp }), ctx);
			return r.error ? r : { seg: r.road, endNodeId: r.endNode };
		},
		split: (m, id, t, ctx) => ME.splitRoadAt(m, id, t, undefined, ctx),
		moveNode: (m, id, x, y) => ME.moveNode(m, id, x, y),
		zAt: (seg, t) => ME.zAt(S.model, seg, UI.ctxHeight(), t),
	});
	tool.stateKey = () => JSON.stringify(O);

	tool.left = function (box) {
		const again = () => UI.refreshPanels(true);
		box.append(UI.tips('road', [
			'点击 = 起点 →(曲线再点控制点)→ 终点；终点自动成为下一条的起点，右键/Esc 结束。T 切直线/曲线。',
			'高度设在节点上：Alt+滚轮调下一个新节点的高度；点在已有节点上沿用它的高度。',
			'落在路中间自动切开建T口；和同层的路交叉自动建十字路口。双击路上一点 = 在此处加一个路口。',
			'按住 Alt：点 = 选节点/道路，拖节点 = 移动，拖选中道路的菱形把手 = 调弧度，空白处拖 = 框选节点。Delete 删除。',
			'拖节点/把手时也遵循下面的吸附开关(角度吸附=让两侧在节点处相切)。',
		]));
		box.append(UI.h('画法'), tool.shapeTabs());
		box.append(UI.h('道路'));
		box.append(UI.row('类型', UI.sel(ROAD_TYPES, O.type, (v) => { O.type = v; applyFitOnly(); again(); })));
		box.append(UI.hint(TYPE_HINTS[O.type]));
		box.append(tool.heightRow());
		box.append(UI.row('名称', UI.text(O.name, (v) => { O.name = v; }, { placeholder: '默认 路N' })));
		box.append(UI.row('车道资产', UI.text(O.asset, (v, i) => { O.asset = v || ME.DEFAULT_ASSET; i.value = O.asset; }, { placeholder: ME.DEFAULT_ASSET })));
		box.append(UI.h('车道'), UI.lanesEditor(O.lanes, (lanes) => { O.lanes = lanes; again(); }));
		box.append(UI.h('行道树 / 路灯'));
		for (const [key, text, fitKey] of [['tree', '行道树', 'treeFitOnly'], ['lamp', '路灯', 'lampFitOnly']]) {
			const blocked = O[fitKey] && !isFitType(O.type);
			box.append(UI.row(text,
				UI.text(O[key], (v) => { O[key] = v; }, { placeholder: blocked ? '该类型无' : '空=无', disabled: blocked }),
				UI.check('仅贴合路面', O[fitKey], (v) => { O[fitKey] = v; applyFitOnly(); again(); }, { title: '勾选：只有类型是平地/贴合时才有内容，换成别的类型自动置空，换回来复原' })));
		}
		box.append(UI.h('吸附'), tool.snapChecks([
			['snapNode', '节点', '已有节点'], ['snapSeg', '道路', '路中间(自动建T口)'], ['snapEdge', '边界', '地图边界(建城外连接点)'],
			['snapLot', '地块角点', '新建/移动节点时'], ['snapAngle', '角度', '新建：直角/平角；拖动：两侧相切'],
		]));
	};

	tool.right = function (box) {
		const m = S.model, sel = S.sel;
		box.append(UI.h('选中'));
		if (!sel || !UI.selExists(sel)) { box.append(UI.hint('无。按住 Alt 点节点或道路。')); return; }
		if (sel.kind === 'nodes') {
			box.append(UI.el('div', null, `框选了 ${sel.ids.filter((id) => nodeOf(id)).length} 个节点`), UI.btn('删除选中节点', UI.deleteSelection));
		} else if (sel.kind === 'node') {
			const n = nodeOf(sel.id), deg = ME.nodeDegree(m, n.id);
			box.append(UI.el('div', null, `节点 ${n.id}${n.extern ? '(城外连接点)' : ''}  连着 ${deg} 条路`));
			box.append(...tool.xyRows(n), tool.nodeHeightRow(n));
			// 红绿灯：只有连着3条及以上路的路口才有这一项(游戏里这种路口默认有灯)。
			if (deg >= 3 && !n.extern) {
				box.append(UI.el('div', { class: 'checks' }, UI.check('红绿灯', n.signal !== false, (v) => UI.modelOp(() => { const q = nodeOf(n.id); if (v) delete q.signal; else q.signal = false; }), { title: '取消勾选 = 这个路口不放红绿灯' })));
			}
			box.append(UI.btn('删除节点及其道路', UI.deleteSelection));
		} else if (sel.kind === 'road') {
			const r = roadOf(sel.id), L = ME.roadLength(m, r), edit = (fn) => UI.modelOp(() => { fn(roadOf(r.id)); });
			box.append(UI.el('div', null, `道路 ${r.id}  长 ${(L * 10).toFixed(0)}m`));
			box.append(UI.row('名称', UI.text(r.name, (v) => edit((q) => { q.name = v || ('路' + q.id); }))));
			box.append(UI.row('类型', UI.sel(ROAD_TYPES, r.type, (v) => edit((q) => { q.type = v; }))));
			box.append(tool.nodeHeightRow(nodeOf(r.a), '起点高度'), tool.nodeHeightRow(nodeOf(r.b), '终点高度'));
			box.append(UI.row('车道资产', UI.text(r.asset || ME.DEFAULT_ASSET, (v) => edit((q) => { q.asset = v || ME.DEFAULT_ASSET; }))));
			box.append(UI.h('车道'), UI.lanesEditor(r.lanes, (lanes) => edit((q) => { q.lanes = lanes; })));
			box.append(UI.h('行道树 / 路灯'));
			box.append(UI.row('行道树', UI.text(r.tree || '', (v) => edit((q) => { q.tree = v; }), { placeholder: '空=无' })));
			box.append(UI.row('路灯', UI.text(r.lamp || '', (v) => edit((q) => { q.lamp = v; }), { placeholder: '空=无' })));
			box.append(UI.tabs(UI.btn('拉直', () => edit((q) => { q.ctrl = null; }), false, { disabled: !r.ctrl }), UI.btn('删除道路', UI.deleteSelection)));
		}
	};
})();
