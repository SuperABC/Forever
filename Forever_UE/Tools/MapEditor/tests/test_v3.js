// node tests/test_v3.js —— 新编辑器(source v3)新增的逻辑：索引、车道开关、红绿灯开关、地块边跨多段路、
// 拖动节点/控制点的角度吸附、绿化顶点吸附、公交站插入/移动、线路和站点命名、环的计划车辆数、结构化警告。
const assert = require('assert');
const ME = require('../core');
const T = new ME.Terrain(256, 256);
const near = (a, b, eps) => Math.abs(a - b) <= (eps === undefined ? 1e-6 : eps);
const road = (m, a, b, extra) => { const r = ME.addRoad(m, Object.assign({ a, b }, extra || {})); assert.ok(!r.error, r.error); return r.road; };
const at = (m, x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
const nodeAt = (m, x, y) => ME.pickNode(m, x, y, 0.2);

// ---- 索引：增删后立刻可查；度数/邻接 ----
{
	const m = ME.newModel(256, 256);
	const r1 = road(m, at(m, 10, 10), at(m, 50, 10));
	const r2 = road(m, at(m, 50, 10), at(m, 50, 50));
	const mid = nodeAt(m, 50, 10);
	assert.strictEqual(ME.nodeOf(m, mid.id), mid);
	assert.strictEqual(ME.roadOf(m, r2.id), r2);
	assert.strictEqual(ME.nodeDegree(m, mid.id), 2);
	assert.deepStrictEqual(ME.roadsAt(m, mid.id).map((r) => r.id), [r1.id, r2.id]);
	ME.deleteRoad(m, r1.id);
	assert.strictEqual(ME.roadOf(m, r1.id), undefined);
	assert.strictEqual(ME.nodeDegree(m, mid.id), 1);
	assert.strictEqual(ME.nodeOf(m, r1.a), undefined, '孤立节点被清理后索引里也没有了');
	// 双击切路(端点变了)之后邻接也是对的
	const n = ME.splitRoadAt(m, r2.id, 0.5);
	assert.strictEqual(ME.nodeDegree(m, n.id), 2);
	assert.ok(near(ME.roadLength(m, r2), 20));
}

// ---- 车道：15种行车道组合 + 四个开关 ----
{
	assert.strictEqual(ME.DRIVE_COMBOS.length, 15);
	assert.deepStrictEqual([ME.DRIVE_COMBOS[0].right, ME.DRIVE_COMBOS[0].left], [1, 1]);
	assert.deepStrictEqual(ME.lanesFromFlags({ right: 2, left: 1, parkRight: true, parkLeft: false, walkRight: true, walkLeft: false }), [2, 1, 1, 1, 0, 0]);
	// 没有车行道的一侧不能有停车道
	assert.deepStrictEqual(ME.lanesFromFlags({ right: 2, left: 0, parkRight: true, parkLeft: true, walkRight: true, walkLeft: true }), [2, 1, 1, 0, 0, 1]);
	const f = ME.laneFlags([2, 1, 1, 0, 0, 1]);
	assert.deepStrictEqual(f, { right: 2, left: 0, parkRight: true, parkLeft: false, walkRight: true, walkLeft: true });
	assert.strictEqual(ME.driveComboIndex([2, 1, 1, 0, 0, 1]), ME.DRIVE_COMBOS.findIndex((c) => c.right === 2 && c.left === 0));
	// 所有组合(15×2×2×2×2，去掉无效停车)都是合法车道，一共192种不同的lanes
	const seen = new Set();
	for (const c of ME.DRIVE_COMBOS) for (let bits = 0; bits < 16; bits++) {
		const lanes = ME.lanesFromFlags({ right: c.right, left: c.left, parkRight: !!(bits & 1), parkLeft: !!(bits & 2), walkRight: !!(bits & 4), walkLeft: !!(bits & 8) });
		assert.ok(ME.lanesValid(lanes), lanes.join());
		seen.add(lanes.join('_'));
	}
	assert.strictEqual(seen.size, 192);
	assert.ok(!ME.lanesValid([0, 0, 1, 0, 0, 1]) && !ME.lanesValid([0, 1, 1, 1, 0, 1]));
	// 旧的48种预设都还在合法范围内
	assert.ok(ME.LANE_PRESETS.every((p) => ME.lanesValid(p.lanes)));
	assert.ok(/双向3车道\(左1右2\) 停车:右 人行道:两侧/.test(ME.lanesText([2, 1, 1, 1, 0, 1])));
}

// ---- 红绿灯开关：只对连着3条及以上路的路口导出；度数降下来自动清掉 ----
{
	const m = ME.newModel(256, 256);
	road(m, at(m, 10, 50), at(m, 50, 50)); road(m, at(m, 50, 50), at(m, 90, 50)); const branch = road(m, at(m, 50, 50), at(m, 50, 90));
	const x = nodeAt(m, 50, 50), end = nodeAt(m, 10, 50);
	assert.strictEqual(ME.nodeDegree(m, x.id), 3);
	const nodeOut = (id) => ME.exportRoadnet(m, T).output.nodes.find((n) => n.id === 'n' + id);
	assert.ok(!('signal' in nodeOut(x.id)), '默认不写signal(游戏默认有灯)');
	x.signal = false; end.signal = false;
	assert.strictEqual(nodeOut(x.id).signal, false);
	assert.ok(!('signal' in nodeOut(end.id)), '不是大路口的节点不导出signal');
	ME.deleteRoad(m, branch.id);
	assert.strictEqual(ME.nodeOf(m, x.id).signal, undefined, '度数降到2，开关自动清掉');
	assert.ok(!('signal' in nodeOut(x.id)));
}

// ---- 地块：一条边跨两段首尾相连的共线直路 ----
{
	const m = ME.newModel(256, 256);
	// 上边被中间节点(60,20)分成两段，中间节点对面(上方)有一条岔路；其余三条边各一条路。
	const top1 = road(m, at(m, 20, 20), at(m, 60, 20), { lanes: [1, 0, 1, 1, 0, 1] });
	const top2 = road(m, at(m, 60, 20), at(m, 120, 20), { lanes: [2, 0, 1, 2, 0, 1] });
	road(m, at(m, 60, 20), at(m, 60, 5));
	road(m, at(m, 120, 20), at(m, 120, 60)); road(m, at(m, 120, 60), at(m, 20, 60)); road(m, at(m, 20, 60), at(m, 20, 20));
	const a = nodeAt(m, 20, 20), b = nodeAt(m, 120, 20);
	const chk = ME.lotBaseRoadCheck(m, T, a.id, b.id);
	assert.ok(!chk.error, chk.error);
	assert.deepStrictEqual(chk.roads.map((r) => r.id), [top1.id, top2.id]);
	const lot = ME.addLot(m, a.id, b.id, 40, 'AREA_RESIDENCE_HIGH'); ME.touch();
	const res = ME.exportRoadnet(m, T);
	const info = ME.describeLot(m, lot, res.roadPieces);
	const top = info.directions.find((d) => d.roads.length === 2);
	assert.ok(top, '有一条边跨了两段路');
	assert.strictEqual(top.road.id, top2.id, '默认登记最长的那一段');
	assert.ok(near(top.auto, 1.5), '自动缩进取最宽那条路的半宽(6条×0.5÷2=1.5)，实际 ' + top.auto);
	assert.strictEqual(info.directions.filter((d) => d.road).length, 4, '四条边都有边界路');
	const d = info.directions.indexOf(top);
	const out = res.output.lots[0];
	assert.strictEqual(out.boundary[String(d)], res.roadPieces.get(top2.id)[0]);
	assert.ok(res.warnings.some((w) => w.includes('宽度不一样')), '两段路宽度不同要警告');
	assert.ok(!res.warnings.some((w) => w.includes('伸进了地块')), '岔路在地块外侧，不警告');
	// 指定登记在短的那一段名下
	lot.frontRoad = [null, null, null, null]; lot.frontRoad[d] = top1.id;
	const res2 = ME.exportRoadnet(m, T);
	assert.strictEqual(res2.output.lots[0].boundary[String(d)], res2.roadPieces.get(top1.id)[0]);
	// 指定了一条不在这条边上的路：退回最长的
	lot.frontRoad[d] = 99999;
	assert.strictEqual(ME.describeLot(m, lot, res2.roadPieces).directions[d].road.id, top2.id);
	// 中间节点有路伸进地块：警告并能定位到那条路
	const inward = road(m, at(m, 60, 20), at(m, 60, 40));
	const res3 = ME.exportRoadnet(m, T);
	const w = res3.warnings.find((x) => x.includes('伸进了地块'));
	assert.ok(w && w.refs.some((r) => r.kind === 'road' && r.id === inward.id) && w.refs.some((r) => r.kind === 'lot' && r.id === lot.id) && w.at);
}
// 不共线/中间断开/有一段是曲线：建不了
{
	const m = ME.newModel(256, 256);
	road(m, at(m, 20, 20), at(m, 60, 22)); road(m, at(m, 60, 22), at(m, 120, 20));   // 中间节点偏了2
	assert.ok(/没有路/.test(ME.lotBaseRoadCheck(m, T, nodeAt(m, 20, 20).id, nodeAt(m, 120, 20).id).error));
	const m2 = ME.newModel(256, 256);
	road(m2, at(m2, 20, 20), at(m2, 60, 20)); road(m2, at(m2, 60, 20), at(m2, 120, 20), { type: 'bridge' });
	assert.ok(/桥/.test(ME.lotBaseRoadCheck(m2, T, nodeAt(m2, 20, 20).id, nodeAt(m2, 120, 20).id).error));
	const m3 = ME.newModel(256, 256);
	road(m3, at(m3, 20, 20), at(m3, 60, 20)); nodeAt(m3, 60, 20).z = 0; road(m3, at(m3, 60, 20), { x: 120, y: 20, z: 1 }, { type: 'fit' });
	assert.ok(/等高|高度/.test(ME.lotBaseRoadCheck(m3, null, nodeAt(m3, 20, 20).id, nodeAt(m3, 120, 20).id).error));
}

// ---- 第14条：拖动节点的角度吸附 ----
{
	// 两侧都是直线：吸到两条路另一端 A、B 的连线
	const m = ME.newModel(256, 256);
	road(m, at(m, 10, 10), at(m, 50, 30)); road(m, at(m, 50, 30), at(m, 90, 10));
	const n = nodeAt(m, 50, 30);
	const s = ME.dragNodeSnap(m, n.id, [48, 10.8], 2);
	assert.ok(s && near(s.point[1], 10) && near(s.point[0], 48), JSON.stringify(s));
	assert.strictEqual(ME.dragNodeSnap(m, n.id, [48, 20], 2), null, '离候选线太远不吸');
	// 连着1条或3条路的节点不吸
	assert.strictEqual(ME.dragNodeSnap(m, nodeAt(m, 10, 10).id, [10, 10.5], 2), null);
	road(m, at(m, 50, 30), at(m, 50, 80));
	assert.strictEqual(ME.dragNodeSnap(m, n.id, [48, 10.8], 2), null);
}
{
	// 一直一曲：松手后(控制点跟着移一半)，直线方向和曲线在节点处的切线共线
	const m = ME.newModel(256, 256);
	road(m, at(m, 10, 50), at(m, 50, 50)); const curve = road(m, at(m, 50, 50), at(m, 90, 90), { ctrl: [80, 40] });
	const n = nodeAt(m, 50, 50), before = ME.cloneModel(m); ME.touch();
	const s = ME.dragNodeSnap(before, n.id, [52, 42.5], 3);   // 满足相切的位置是直线 y=52-x/5，鼠标离它约0.9
	assert.ok(s, '应该吸附');
	ME.moveNode(m, n.id, s.point[0], s.point[1]);
	const c = ME.roadOf(m, curve.id).ctrl, A = ME.nodeOf(m, m.roads[0].a);
	const cross = (n.x - A.x) * (c[1] - n.y) - (n.y - A.y) * (c[0] - n.x);
	assert.ok(Math.abs(cross) < 1e-6, '直线A→N和N→控制点应该共线，叉积=' + cross);
	assert.ok(near(c[0], 80 + (s.point[0] - 50) / 2) && near(c[1], 40 + (s.point[1] - 50) / 2), '控制点跟着移了一半');
}
{
	// 两侧都是曲线：松手后节点在两个控制点的连线上
	const m = ME.newModel(256, 256);
	const r1 = road(m, at(m, 10, 60), at(m, 50, 50), { ctrl: [30, 40] }), r2 = road(m, at(m, 50, 50), at(m, 90, 60), { ctrl: [70, 70] });
	const n = nodeAt(m, 50, 50), before = ME.cloneModel(m); ME.touch();
	const s = ME.dragNodeSnap(before, n.id, [51, 60], 3);   // 满足条件的位置是过(10,30)、方向(4,3)的直线
	assert.ok(s);
	ME.moveNode(m, n.id, s.point[0], s.point[1]);
	const p1 = ME.roadOf(m, r1.id).ctrl, p2 = ME.roadOf(m, r2.id).ctrl;
	const cross = (p2[0] - p1[0]) * (n.y - p1[1]) - (p2[1] - p1[1]) * (n.x - p1[0]);
	assert.ok(Math.abs(cross) < 1e-6, '节点应该在两个控制点的连线上，叉积=' + cross);
}

// ---- 第15条：拖动曲线控制点的角度吸附 ----
{
	const m = ME.newModel(256, 256);
	const curve = road(m, at(m, 50, 50), at(m, 90, 90), { ctrl: [80, 55] });
	assert.strictEqual(ME.dragCtrlSnap(m, curve, [70, 50.5], 2), null, '两端都没连别的路：不吸附');
	road(m, at(m, 10, 50), at(m, 50, 50));          // 起点接一条水平直路：延长线是 y=50 向右
	let s = ME.dragCtrlSnap(m, curve, [70, 50.8], 2);
	assert.ok(s && near(s.point[1], 50) && near(s.point[0], 70) && !s.both);
	assert.strictEqual(ME.dragCtrlSnap(m, curve, [30, 50.5], 2), null, '只吸延长线(背离那条路的一侧)，不吸路本身那一侧');
	road(m, at(m, 90, 90), at(m, 90, 130));         // 终点接一条竖直直路：延长线是 x=90 向上
	s = ME.dragCtrlSnap(m, curve, [89, 51], 2);
	assert.ok(s && s.both && near(s.point[0], 90) && near(s.point[1], 50), '两端都有：靠近交点时吸到交点 ' + JSON.stringify(s));
	s = ME.dragCtrlSnap(m, curve, [90.7, 70], 2);
	assert.ok(s && !s.both && near(s.point[0], 90) && near(s.point[1], 70));
	// 相邻的是弯路：延长线方向 = 它的控制点到节点的方向
	const m2 = ME.newModel(256, 256);
	const c2 = road(m2, at(m2, 50, 50), at(m2, 90, 90), { ctrl: [80, 55] });
	road(m2, at(m2, 10, 10), at(m2, 50, 50), { ctrl: [30, 50] });   // 到(50,50)时切线水平向右
	s = ME.dragCtrlSnap(m2, c2, [66, 50.4], 2);
	assert.ok(s && near(s.point[1], 50) && near(s.point[0], 66));
}

// ---- 绿化顶点吸附：六个开关，点优先于线，道路吸到路边 ----
{
	const m = ME.newModel(256, 256);
	road(m, at(m, 20, 20), at(m, 100, 20));   // 半宽1，路边 y=19 / y=21
	ME.addGreen(m, [[40, 40], [60, 40], [60, 60]], '');
	const all = { node: true, road: true, lot: true, green: true, tnode: true, tconn: true }, none = {};
	assert.deepStrictEqual(ME.greenSnap(m, [50, 21.3], all, 0.5), { kind: 'road', point: [50, 21] });
	assert.deepStrictEqual(ME.greenSnap(m, [50, 18.8], all, 0.5), { kind: 'road', point: [50, 19] });
	assert.strictEqual(ME.greenSnap(m, [50, 21.3], none, 0.5).kind, 'free');
	assert.strictEqual(ME.greenSnap(m, [50, 21.3], { node: true }, 0.5).kind, 'free');
	assert.deepStrictEqual(ME.greenSnap(m, [20.3, 20.2], all, 0.5), { kind: 'node', point: [20, 20] }, '节点优先于路边');
	assert.deepStrictEqual(ME.greenSnap(m, [60.2, 40.1], all, 0.5), { kind: 'green', point: [60, 40] });
	assert.strictEqual(ME.greenSnap(m, [60.2, 40.1], all, 0.5, { greenId: m.greens[0].id, index: 1 }).kind, 'free', '拖动时不吸自己');
	ME.addTConn(m, { a: { x: 20, y: 80, z: 0 }, b: { x: 100, y: 80, z: 0 }, routeId: 'route_train' });
	assert.deepStrictEqual(ME.greenSnap(m, [50, 80.3], all, 0.5), { kind: 'tconn', point: [50, 80] });
	assert.deepStrictEqual(ME.greenSnap(m, [20.2, 80.2], all, 0.5), { kind: 'tnode', point: [20, 80] });
}

// ---- 公交：在线路中间插入站、移动站；开不通时不动 ----
{
	const m = ME.newModel(256, 256);
	const P = [[20, 20], [60, 20], [60, 60], [20, 60]], roads = [];
	for (let i = 0; i < 4; i++) roads.push(road(m, at(m, ...P[i]), at(m, ...P[(i + 1) % 4])));
	const line = ME.addBusLine(m, [{ road: roads[0].id, t: 0.5, side: 0 }, { road: roads[2].id, t: 0.5, side: 0 }]).line;
	const paths = ME.busLinePaths(m, line);
	const hop = ME.busNearestHop(m, line, 60.3, 40, paths);
	assert.strictEqual(hop.index, 0, '(60,40)在第1站→第2站的路上');
	const snap = ME.busSnap(m, 60.6, 40, 0.5);
	const ins = ME.insertBusStop(m, line.id, hop.index, snap);
	assert.ok(ins.stop && line.stops.length === 3 && line.stops[1] === ins.stop);
	assert.ok(ME.busLinePaths(m, line).every(Boolean));
	// 移动：同一路同一侧往下游挪
	assert.ok(ME.moveBusStop(m, ins.stop.id, { road: roads[1].id, t: 0.8, side: snap.side }).stop);
	assert.ok(near(ins.stop.t, 0.8));
	// 挪到单行道没有车道的一侧：拒绝且不动
	roads[3].lanes = [2, 0, 1, 0, 0, 1];
	const bad = ME.moveBusStop(m, ins.stop.id, { road: roads[3].id, t: 0.5, side: 1 });
	assert.ok(bad.error && ins.stop.road === roads[1].id);
	// 名字导出
	line.name = '1路'; line.stops[0].name = '东门';
	const out = ME.exportRoadnet(m, T).output.transit.roadLines[0];
	assert.strictEqual(out.name, '1路');
	assert.strictEqual(out.stops[0].name, '东门');
	assert.ok(!('name' in out.stops[1]), '没起名的站不写name');
}

// ---- 线路环：名字、计划车辆数(0=不投放，缺省/负数=不写)，预设(车站)名字 ----
{
	const data = ME.readRoadnet(require('fs').readFileSync(require('path').join(__dirname, '..', 'samples', 'transit.roadnet'), 'utf8'));
	const m = ME.migrateModel(data.source);
	const loop = m.transit.loops[0];
	delete loop.vehicles; delete loop.name;   // 夹具里这个环本来带着名字和计划车辆数(CoreTest 用)，这里从没填的状态测起
	const exportLoop = () => ME.exportRoadnet(m, T).output.transit.loops[0];
	assert.ok(!('vehicles' in exportLoop()) && !('name' in exportLoop()));
	loop.vehicles = 0; loop.name = '环线';
	assert.strictEqual(exportLoop().vehicles, 0);
	assert.strictEqual(exportLoop().name, '环线');
	loop.vehicles = 6; assert.strictEqual(exportLoop().vehicles, 6);
	loop.vehicles = -1; assert.ok(!('vehicles' in exportLoop()));
	loop.vehicles = null; assert.ok(!('vehicles' in exportLoop()));
	const preset = m.lots[0].presets[0];
	preset.name = '火车北站';
	const out = ME.exportRoadnet(m, T).output;
	assert.strictEqual(out.presets[0].name, '火车北站');
	assert.ok(!('name' in out.presets[1]));
}

// ---- 结构化警告：能定位到元素 ----
{
	const m = ME.newModel(256, 256);
	const r1 = road(m, { x: 10, y: 50, z: 0 }, { x: 90, y: 50, z: 0 }, { type: 'bridge' });
	const r2 = road(m, { x: 50, y: 10, z: 0.3 }, { x: 50, y: 90, z: 0.3 }, { type: 'bridge' });
	const ws = ME.validate(m, T);
	const w = ws.find((x) => x.includes('净空'));
	assert.ok(w, ws.map(String).join('\n'));
	assert.deepStrictEqual(w.refs.map((r) => r.kind + r.id).sort(), ['road' + r1.id, 'road' + r2.id].sort());
	assert.ok(near(w.at[0], 50, 1e-3) && near(w.at[1], 50, 1e-3));
	assert.strictEqual(String(w), w.text);
	const c = ME.addTConn(m, { a: { x: 10, y: 120, z: 0 }, b: { x: 90, y: 120, z: 0 } }).conn;
	const tw = ME.exportRoadnet(m, T).warnings.find((x) => x.includes('没有填route id'));
	assert.deepStrictEqual(tw.refs, [{ kind: 'tconn', id: c.id }]);
}
console.log('test_v3 OK');
