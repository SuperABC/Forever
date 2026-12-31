// 文档模型的基础设施(纯逻辑，无DOM)：按id的索引、节点→道路邻接、修订号、结构化警告、版本迁移。
// 其它core模块都建在这上面，必须第一个加载。
//
// "网"(net)：{nodes:[{id,x,y,z,extern?}], roads:[{id,a,b,ctrl,type,...}]}。路网直接传model；独立线路传 ME.transitView(model)
// (nodes=transit.nodes，roads=transit.conns)。几何/高度/校验函数都按net写，两种网共用。
//
// 索引：nodeOf/roadOf/roadsAt/nodeDegree 都是O(1)(按数组对象缓存一张Map)。失效条件：数组被换掉(filter产生新数组)、长度变了、
// 或者有人调了 ME.touch()。只改坐标/属性不影响索引；改了端点(road.a/b)但长度没变的地方必须自己调 touch()。
(function (root) {
	const ME = root.ME = root.ME || {};

	const VERSION = 3;
	let epoch = 0;
	const NODE_IX = new WeakMap(), ROAD_IX = new WeakMap();
	const EMPTY = Object.freeze([]);

	// 模型被改过(增删、改端点)：所有索引和按修订号缓存的派生数据都作废。UI每次可撤销操作/撤销/重做之后也调一次。
	function touch() { epoch++; }
	function revision() { return epoch; }

	function nodeIndex(net) {
		const list = net.nodes;
		let e = NODE_IX.get(list);
		if (!e || e.len !== list.length || e.epoch !== epoch) {
			const byId = new Map();
			for (const n of list) byId.set(n.id, n);
			e = { len: list.length, epoch, byId };
			NODE_IX.set(list, e);
		}
		return e.byId;
	}
	function roadIndex(net) {
		const list = net.roads;
		let e = ROAD_IX.get(list);
		if (!e || e.len !== list.length || e.epoch !== epoch) {
			const byId = new Map(), adj = new Map();
			for (const r of list) {
				byId.set(r.id, r);
				for (const id of (r.a === r.b ? [r.a] : [r.a, r.b])) { let l = adj.get(id); if (!l) adj.set(id, l = []); l.push(r); }
			}
			e = { len: list.length, epoch, byId, adj };
			ROAD_IX.set(list, e);
		}
		return e;
	}
	function nodeOf(net, id) { return nodeIndex(net).get(id); }
	function roadOf(net, id) { return roadIndex(net).byId.get(id); }
	// 连着这个节点的路(只读，不要改返回的数组)。
	function roadsAt(net, nodeId) { return roadIndex(net).adj.get(nodeId) || EMPTY; }
	function nodeDegree(net, nodeId) {
		let d = 0;
		for (const r of roadsAt(net, nodeId)) { if (r.a === nodeId) d++; if (r.b === nodeId) d++; }
		return d;
	}

	// ---- 结构化警告 ----
	// {text, refs:[{kind,id}], at:[x,y]|null}。kind: node/road/lot/preset/green/tnode/tconn/tloop/bline/bstop。
	// toString()=text，所以正则 test、字符串拼接照常能用；界面点一条警告时按refs/at定位。
	function Warning(text, refs, at) { this.text = text; this.refs = refs || []; this.at = at || null; }
	Warning.prototype.toString = function () { return this.text; };
	// 警告以前是纯字符串：常用的字符串判断直接转给text，调用方(测试、界面过滤)不用到处写 .text。
	for (const name of ['includes', 'indexOf', 'startsWith', 'match']) Warning.prototype[name] = function (...args) { return this.text[name](...args); };
	// refs: [[kind,id],...]
	function W(list, refs, text, at) {
		const w = new Warning(text, (refs || []).filter((r) => r && r[1] !== undefined && r[1] !== null).map((r) => ({ kind: r[0], id: r[1] })), at);
		list.push(w);
		return w;
	}

	// ---- 模型 ----
	function newModel(mapW, mapH) {
		return { version: VERSION, mapW, mapH, nodes: [], roads: [], lots: [], greens: [], transit: { nodes: [], conns: [], loops: [], roadLines: [] }, nextId: 1 };
	}
	function cloneModel(model) { return JSON.parse(JSON.stringify(model)); }

	// 打开文件后调：补齐缺的数组，把v2升到v3(v3只是多了可选字段：node.signal、lot.frontRoad、green.adj、
	// preset.name、loop.name/vehicles、roadLine.name、stop.name，所以v2→v3不用改数据)。v1(路自己带height)不再支持。
	function migrateModel(model) {
		if (!(model.version >= 2)) throw new Error('这个.roadnet是很早的版本(version ' + model.version + ')，新编辑器不再支持；请用旧编辑器打开另存一次');
		model.nodes = model.nodes || []; model.roads = model.roads || []; model.lots = model.lots || []; model.greens = model.greens || [];
		if (!model.transit) model.transit = { nodes: [], conns: [], loops: [], roadLines: [] };
		const t = model.transit;
		t.nodes = t.nodes || []; t.conns = t.conns || []; t.loops = t.loops || []; t.roadLines = t.roadLines || [];
		for (const r of model.roads) { if (!r.asset) r.asset = 'default'; if (r.tree === undefined) r.tree = ''; if (r.lamp === undefined) r.lamp = ''; }
		for (const l of model.lots) { if (!l.presets) l.presets = []; if (!l.margin) l.margin = [null, null, null, null]; }
		for (const g of model.greens) { if (!g.links) g.links = []; if (g.modId === undefined) g.modId = ''; }
		model.version = VERSION;
		touch();
		return model;
	}

	ME.MODEL_VERSION = VERSION;
	ME.touch = touch;
	ME.revision = revision;
	ME.nodeOf = nodeOf;
	ME.roadOf = roadOf;
	ME.roadsAt = roadsAt;
	ME.nodeDegree = nodeDegree;
	ME.Warning = Warning;
	ME.W = W;
	ME.newModel = newModel;
	ME.cloneModel = cloneModel;
	ME.migrateModel = migrateModel;
	if (typeof module !== 'undefined') module.exports = ME;
})(typeof window !== 'undefined' ? window : globalThis);
