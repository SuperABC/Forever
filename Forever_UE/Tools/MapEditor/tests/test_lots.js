// node tests/test_lots.js —— 地块：方向标签、边界road、margin、导出、可建造检查。
const assert = require('assert');
const ME = require('../core');
const free = (x, y) => ({ x, y });

const m = ME.newModel(256, 256);
// 一个20x20的方框路 + 外圈
const corners = [[100, 100], [140, 100], [140, 140], [100, 140]];
for (let i = 0; i < 4; i++) {
	const a = corners[i], b = corners[(i + 1) % 4];
	const prev = m.nodes.find((n) => n.x === a[0] && n.y === a[1]);
	const next = m.nodes.find((n) => n.x === b[0] && n.y === b[1]);
	ME.addRoad(m, { a: prev ? { node: prev.id } : free(a[0], a[1]), b: next ? { node: next.id } : free(b[0], b[1]) });
}
assert.strictEqual(m.roads.length, 4);
const nw = m.nodes.find((n) => n.x === 100 && n.y === 100);
const ne = m.nodes.find((n) => n.x === 140 && n.y === 100);
// 往南(+y)深度40：A=nw,B=ne，法线 (-dy,dx)/len*depth = (0, 1)*depth → 向南为正。
const lot = ME.addLot(m, nw.id, ne.id, 30, 'AREA_COMMERCE_HIGH');

const t = new ME.Terrain(256, 256);
const { output, warnings } = ME.exportRoadnet(m, t);
assert.strictEqual(output.lots.length, 1);
const out = output.lots[0];
// 北边(2)是nw-ne的那条路；西边、东边各自落在一条更长的路上(只占那条路的一部分，进深30<路长40)，也算临街；南边没有路。
// 轴对齐时：南边(3)=第一条(nw-ne)路在北侧还是南侧由几何决定，这里 A-B 在最北，所以是北(2)。
const north = out.boundary['2'];
assert.ok(north !== undefined, 'north boundary missing: ' + JSON.stringify(out.boundary));
assert.strictEqual(out.margin[2], 1); // 2车道+2人行道=4条*0.5=宽2，半宽1
assert.strictEqual(out.margin[0], 1);
assert.strictEqual(out.margin[1], 1);
assert.strictEqual(out.margin[3], 0);
assert.deepStrictEqual(Object.keys(out.boundary).sort(), ['0', '1', '2']);
assert.ok(!warnings.some((w) => w.includes('不是可建设区域')));

// 自定义缩进覆盖自动值。
lot.margin = [1, null, 0.25, null];
const o2 = ME.exportRoadnet(m, t).output.lots[0];
assert.strictEqual(o2.margin[0], 1);
assert.strictEqual(o2.margin[2], 0.25);

// 可建设只看高度：高度为0的山地形不报警，抬高之后的地块报警。
t.beginStroke(); t.brush('paint', 120, 115, 5, { terrain: 'terrain_mountain' }); t.endStroke();
assert.ok(!ME.exportRoadnet(m, t).warnings.some((w) => w.includes('不是可建设区域')));
t.beginStroke(); t.brush('raise', 120, 115, 5, { strength: 1 }); t.endStroke();
assert.ok(ME.exportRoadnet(m, t).warnings.some((w) => w.includes('不是可建设区域')));
// 占位分区不检查可建设性：同一块地改成AREA_PLACEHOLDER就不再报警，仍然导出。
const oldArea = lot.area; lot.area = 'AREA_PLACEHOLDER';
{ const r = ME.exportRoadnet(m, t); assert.ok(!r.warnings.some((w) => w.includes('不是可建设区域'))); assert.strictEqual(r.output.lots[0].area, 'AREA_PLACEHOLDER'); }
lot.area = oldArea;

// 旋转后的方向标签仍是四个互不相同的边。
const m2 = ME.newModel(256, 256);
const a = ME.addNode(m2, 100, 100), b = ME.addNode(m2, 120, 112);
const l2 = ME.addLot(m2, a.id, b.id, 15, 'AREA_TEST');
const c2 = ME.lotCorners(m2, l2);
const o = ME.orderCorners(c2);
assert.strictEqual(new Set(Object.values(o.edges).map((e) => JSON.stringify(e))).size, 4);


// 非0高度地块：地块z=两个基准节点z的均值，corners带第3个数；路必须水平且和地块等高才算边界路；基准点高度不一致报警告；平台上可建设性只看极差。
{
	const H = 3.7;
	const m3 = ME.newModel(256, 256);
	const pts = [[100, 100], [140, 100], [140, 140], [100, 140]];
	const ids = pts.map((p) => ME.addNode(m3, p[0], p[1], false, H).id);
	for (let i = 0; i < 4; i++) ME.addRoad(m3, { a: { node: ids[i] }, b: { node: ids[(i + 1) % 4] } });
	assert.strictEqual(m3.roads.length, 4);
	const lot3 = ME.addLot(m3, ids[0], ids[1], 40, 'AREA_RESIDENCE_HIGH');
	assert.strictEqual(ME.lotZ(m3, lot3), H);
	assert.ok(ME.lotCorners(m3, lot3).every((c) => c.length === 3 && c[2] === H));
	const t3 = new ME.Terrain(256, 256);
	t3.beginStroke(); t3.brush('flatten', 120, 120, 60, { strength: 1, target: H, allowFlat: true }); t3.endStroke();
	const r3 = ME.exportRoadnet(m3, t3);
	assert.ok(!r3.warnings.some((w) => w.includes('不是可建设区域')), '抹平到H的平台上可建: ' + r3.warnings.join('|'));
	assert.ok(!r3.warnings.some((w) => w.includes('基准点高度不一致')));
	const o3 = r3.output.lots[0];
	assert.ok(o3.corners.every((c) => c.length === 3 && c[2] === H), JSON.stringify(o3.corners));
	assert.ok(o3.boundary['2'] !== undefined && o3.boundary['0'] !== undefined && o3.boundary['1'] !== undefined && o3.boundary['3'] !== undefined, '四边都有同高的路');
	// 没抹平的地方(z=0平地的地形)：平台高度和地形没关系，但地形不平(斜坡)就报警
	const slope = new ME.Terrain(256, 256);
	for (let y = 0; y < 256; y++) for (let x = 0; x < 256; x++) slope.height[y * 256 + x] = x * 0.01;
	assert.ok(ME.exportRoadnet(m3, slope).warnings.some((w) => w.includes('不是可建设区域')));
	// 其中一条路抬高0.5：不水平的路不是边界路；整条南边路(和地块不同高)也不是
	m3.nodes.find((n) => n.id === ids[2]).z = H + 0.5;
	const o4 = ME.exportRoadnet(m3, t3).output.lots[0];
	assert.ok(o4.boundary['1'] === undefined && o4.boundary['3'] === undefined, '连着抬高节点的路(不水平)不算边界: ' + JSON.stringify(o4.boundary));
	assert.ok(o4.boundary['2'] !== undefined && o4.boundary['0'] !== undefined, '另外两条水平且等高的路仍是边界');
	// 路水平但和地块不同高：南边两个节点都抬高0.5(南边路水平但z=H+0.5)，东西路不水平，只有基准边(北边路)同高
	m3.nodes.find((n) => n.id === ids[3]).z = H + 0.5;
	const o5 = ME.exportRoadnet(m3, t3).output.lots[0];
	assert.deepStrictEqual(Object.keys(o5.boundary), ['2'], '只有和地块同高的北边路是边界: ' + JSON.stringify(o5.boundary));
	// 基准点高度不一致 -> 警告，z取均值
	const m4 = ME.newModel(256, 256);
	const p = ME.addNode(m4, 100, 100, false, 2), q = ME.addNode(m4, 120, 100, false, 2.5);
	const l4 = ME.addLot(m4, p.id, q.id, 10, 'AREA_TEST');
	assert.strictEqual(ME.lotZ(m4, l4), 2.25);
	assert.ok(ME.exportRoadnet(m4, new ME.Terrain(256, 256)).warnings.some((w) => w.includes('基准点高度不一致')));
	// 容差：z差4e-6不算不一致，也不影响边界判断
	q.z = 2 + 4e-6;
	assert.ok(!ME.exportRoadnet(m4, new ME.Terrain(256, 256)).warnings.some((w) => w.includes('基准点高度不一致')));
}
// 建地块的强制规则：基准路校验 + 足迹抹平 + 锁定掩码。
{
	const build = (type, za, zb) => {
		const mm = ME.newModel(128, 128);
		const a = ME.addNode(mm, 40, 40, false, za), b = ME.addNode(mm, 80, 40, false, zb);
		const res = ME.addRoad(mm, { a: { node: a.id }, b: { node: b.id }, type });
		return { mm, a, b, road: res.road };
	};
	const flat = new ME.Terrain(128, 128);
	// 没有路
	{ const mm = ME.newModel(128, 128); const a = ME.addNode(mm, 10, 10), b = ME.addNode(mm, 30, 10); assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error.includes('没有路')); }
	// 平地路：两端等高且等于地形(0) -> 通过，z=0
	{ const { mm, a, b } = build('ground', 0, 0); const r = ME.lotBaseRoadCheck(mm, flat, a.id, b.id); assert.ok(r.road && r.z === 0, JSON.stringify(r)); }
	// 平地路：两端等高但不等于地形 -> 不通过
	{ const { mm, a, b } = build('ground', 1, 1); assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error.includes('地形高度')); }
	// 平地路：两端不等高 -> 不通过
	{ const { mm, a, b } = build('ground', 0, 0.5); assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error); }
	// 地形贴合路面(fit)：两端等高即可，不要求等于地形
	{ const { mm, a, b } = build('fit', 3.7, 3.7); const r = ME.lotBaseRoadCheck(mm, flat, a.id, b.id); assert.ok(r.road && r.z === 3.7, JSON.stringify(r)); }
	{ const { mm, a, b } = build('fit', 3.7, 3.8); assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error.includes('两端高度不同')); }
	// 路面贴合地形(hug)/桥等其他类型 -> 不通过；曲线路 -> 不通过
	{ const { mm, a, b } = build('hug', 0, 0); assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error.includes('路面贴合地形')); }
	{ const { mm, a, b, road } = build('fit', 2, 2); road.ctrl = [60, 50]; assert.ok(ME.lotBaseRoadCheck(mm, flat, a.id, b.id).error.includes('曲线')); }

	// 足迹 = 覆盖格(格心在矩形内)外扩一圈；抹平到地块z；锁定掩码；占位分区不锁
	const { mm, a, b } = build('fit', 6, 6);
	const lot = ME.addLot(mm, a.id, b.id, 20, 'AREA_RESIDENCE_HIGH');
	const t = new ME.Terrain(128, 128);
	for (let i = 0; i < t.height.length; i++) t.height[i] = ((i % 128) * 0.37 + ((i / 128) | 0) * 0.11) % 3;   // 起伏地形
	const corners = ME.lotCorners(mm, lot);
	const foot = ME.lotFootprint(t, corners);
	assert.strictEqual(foot.length, (40 + 2) * (20 + 2), '足迹=40x20覆盖格外扩一圈');
	{ // 边界不在整数上：只要格子和地块有重叠(哪怕格心在外面)，它的3x3都在足迹里；贴边不算重叠
		const fc = [[10.3, 10.3, 0], [30.3, 10.3, 0], [30.3, 20.3, 0], [10.3, 20.3, 0]];
		const set = new Set(ME.lotFootprint(t, fc));
		for (let y = 9; y <= 21; y++) for (let x = 9; x <= 31; x++) {
			if (!(x + 1 > 10.3 && x < 30.3 && y + 1 > 10.3 && y < 20.3)) continue;
			for (let oy = -1; oy <= 1; oy++) for (let ox = -1; ox <= 1; ox++) assert.ok(set.has((y + oy) * 128 + x + ox), `cell ${x},${y} 的3x3缺 ${ox},${oy}`);
		}
		// 旋转45度的菱形：任取格子中心在菱形内的格子，3x3也都在
		const dc = [[40, 30, 0], [50, 40, 0], [40, 50, 0], [30, 40, 0]];
		const dset = new Set(ME.lotFootprint(t, dc));
		for (let y = 0; y < 128; y++) for (let x = 0; x < 128; x++) {
			if (Math.abs(x + 0.5 - 40) + Math.abs(y + 0.5 - 40) >= 10) continue;
			for (let oy = -1; oy <= 1; oy++) for (let ox = -1; ox <= 1; ox++) assert.ok(dset.has((y + oy) * 128 + x + ox));
		}
	}
	t.beginStroke();
	const n = ME.flattenLotTerrain(t, mm, lot, null);
	const act = t.endStroke();
	assert.strictEqual(n, foot.length);
	assert.ok(foot.every((i) => t.height[i] === Math.fround(6)));
	assert.strictEqual(t.countNonBuildable(40, 40, 80, 60), 0, '覆盖区全部可建设');
	assert.ok(ME.exportRoadnet(mm, t).warnings.every((w) => !w.includes('不是可建设区域')));
	t.applyCells(act.indices, act.before);
	assert.ok(t.countNonBuildable(40, 40, 80, 60) > 0, '撤销后恢复起伏');
	const mask = ME.lotLockMask(mm, t);
	assert.ok(foot.every((i) => mask[i] === 1) && mask.reduce((s, v) => s + v, 0) === foot.length);
	assert.strictEqual(ME.lotLockMask(mm, t, lot.id), null, 'excludeLotId排除自己');
	lot.area = 'AREA_PLACEHOLDER';
	assert.strictEqual(ME.lotLockMask(mm, t), null, '占位分区不锁定');
	lot.area = 'AREA_RESIDENCE_HIGH';
	// 抹平时避开别的地块的足迹
	const c = ME.addNode(mm, 40, 120, false, 6), d = ME.addNode(mm, 80, 120, false, 6);
	ME.addRoad(mm, { a: { node: c.id }, b: { node: d.id }, type: 'fit' });
	const lot2 = ME.addLot(mm, c.id, d.id, -20, 'AREA_RESIDENCE_HIGH');   // 向北伸出，足迹y=100..121，和lot(y=40..61)不重叠
	assert.ok(ME.lotFootprint(t, ME.lotCorners(mm, lot2)).every((i) => !mask[i]));
	// 把lot2的足迹拉大到和lot的足迹重叠，重叠格不被抹平
	lot2.depth = -64;   // 一直到y=56
	const lock1 = ME.lotLockMask(mm, t, lot2.id);
	const probe = 58 * 128 + 60;   // lot足迹里(y 39..61)且在lot2覆盖内
	t.height[probe] = 1.234;
	t.beginStroke(); ME.flattenLotTerrain(t, mm, lot2, lock1); t.endStroke();
	assert.strictEqual(t.height[probe], Math.fround(1.234), '别的地块足迹里的格子不动');
}

// ---- 地块的一条边只占一条路的一部分：基准点落在路中间 {road, t} ----
{
	const T = new ME.Terrain(256, 256);
	const build = () => {
		const mm = ME.newModel(256, 256);
		// 一条东西向的长路 y=100, x=50..150；它的东端再接一段共线的路 150..200；北边 y=80 还有一条平行的路 50..150。
		const main = ME.addRoad(mm, { a: { x: 50, y: 100 }, b: { x: 150, y: 100 } }).road;
		const ext = ME.addRoad(mm, { a: { node: main.b }, b: { x: 200, y: 100 } }).road;
		const par = ME.addRoad(mm, { a: { x: 50, y: 80 }, b: { x: 150, y: 80 } }).road;
		return { mm, main, ext, par };
	};
	const near = (a, b) => Math.abs(a - b) < 1e-9;
	{
		const { mm, main } = build();
		// 沿路边 x=75..125(占这条100长的路中间一半)，往南伸20。
		const chk = ME.lotBaseRoadCheck(mm, T, { road: main.id, t: 0.25 }, { road: main.id, t: 0.75 });
		assert.ok(!chk.error && chk.roads.length === 1 && chk.roads[0] === main, JSON.stringify(chk.error));
		const lot = ME.addLot(mm, { road: main.id, t: 0.25 }, { road: main.id, t: 0.75 }, 20, 'AREA_RESIDENCE_HIGH');
		const cs = ME.lotCorners(mm, lot);
		assert.deepStrictEqual(cs.map((c) => [c[0], c[1]]), [[75, 100], [125, 100], [125, 120], [75, 120]]);
		const out = ME.exportRoadnet(mm, T);
		assert.strictEqual(out.output.lots.length, 1);
		assert.deepStrictEqual(Object.keys(out.output.lots[0].boundary), ['2'], '只有沿路的那条边(北)临街');
		assert.strictEqual(out.output.lots[0].margin[2], 1);
		assert.ok(!out.warnings.some((w) => w.includes('没有任何一条边沿着路')));
		// 路在节点处被拖歪：基准点跟着路走，边不再是直线路的一部分时照样导出(只是可能不再临街)。
		// 把路在地块中间切开(t=0.5)：a留在前半段、b落到后半段，位置不变，这条边现在跨两段路。
		const node = ME.splitRoadAt(mm, main.id, 0.5);
		ME.touch();
		assert.ok(ME.isLotRoadRef(lot.a) && lot.a.road === main.id && near(lot.a.t, 0.5));
		assert.ok(ME.isLotRoadRef(lot.b) && lot.b.road !== main.id && near(lot.b.t, 0.5));
		assert.deepStrictEqual(ME.lotCorners(mm, lot).map((c) => [c[0], c[1]]), [[75, 100], [125, 100], [125, 120], [75, 120]]);
		const info = ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 }));
		const north = info.directions[2];
		assert.strictEqual(north.roads.length, 2, '切开后这条边跨两段路');
		assert.ok(node && node.x === 100);
		// 正好切在基准点上：基准点改成挂在新节点上。
		const n2 = ME.splitRoadAt(mm, main.id, 0.5);   // 前半段 50..100 的中点=75=a所在的位置
		ME.touch();
		assert.strictEqual(lot.a, n2.id);
		assert.deepStrictEqual(ME.lotCorners(mm, lot).map((c) => [c[0], c[1]]), [[75, 100], [125, 100], [125, 120], [75, 120]]);
		// 删掉b所在的路：b原地变成独立节点，地块还在原处(之后再画一条路穿过它就又接回去)。
		const bRoad = lot.b.road;
		ME.deleteRoad(mm, bRoad);
		ME.touch();
		assert.ok(mm.lots.includes(lot) && typeof lot.b === 'number' && ME.nodeOf(mm, lot.b));
		assert.deepStrictEqual(ME.lotCorners(mm, lot).map((c) => [c[0], c[1]]), [[75, 100], [125, 100], [125, 120], [75, 120]]);
	}
	{
		// 一条边跨两段共线的路、而且两头都只占一部分：a在主路3/4处(x=125)，b在延长段的中点(x=175)。
		const { mm, main, ext } = build();
		const chk = ME.lotBaseRoadCheck(mm, T, { road: main.id, t: 0.75 }, { road: ext.id, t: 0.5 });
		assert.ok(!chk.error && chk.roads.length === 2);
		const lot = ME.addLot(mm, { road: main.id, t: 0.75 }, { road: ext.id, t: 0.5 }, 20, 'AREA_RESIDENCE_HIGH');
		const info = ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 }));
		const d = info.directions.find((x) => x.roads.length);
		assert.deepStrictEqual(d.roads.map((r) => r.id).sort(), [main.id, ext.id].sort());
		lot.b = { road: ext.id, t: 0.8 };   // 现在延长段盖住40、主路盖住25：登记在盖住更长的那段名下
		assert.strictEqual(ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 })).directions.find((x) => x.roads.length).road, ext);
		lot.frontRoad = [null, null, null, null]; lot.frontRoad[info.directions.indexOf(d)] = main.id;   // 手动指定优先
		assert.strictEqual(ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 })).directions.find((x) => x.roads.length).road, main);
	}
	{
		// 往北伸20：对边正好落在平行的那条路上(也只占它的一部分) → 两条边都临街。
		const { mm, main, par } = build();
		const lot = ME.addLot(mm, { road: main.id, t: 0.25 }, { road: main.id, t: 0.75 }, -20, 'AREA_RESIDENCE_HIGH');
		const info = ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 }));
		const withRoad = info.directions.filter((x) => x.road).map((x) => x.road.id).sort();
		assert.deepStrictEqual(withRoad, [main.id, par.id].sort());
		// 对边差一点没落在路上(进深19)：只剩一条边临街。
		lot.depth = -19;
		assert.strictEqual(ME.describeLot(mm, lot, ME.roadPieceMap(mm, { height: () => 0 })).directions.filter((x) => x.road).length, 1);
	}
	{
		// 沿路边伸出了路的尽头(路只盖住一部分)：不算沿着路。两个点不在同一条直线的路上：也不行。
		const { mm, main, par } = build();
		const a = ME.nodeOf(mm, main.a), free = ME.addNode(mm, 30, 100);
		assert.ok(/没有路/.test(ME.lotBaseRoadCheck(mm, T, free.id, { road: main.id, t: 0.5 }).error));
		assert.ok(/没有路/.test(ME.lotBaseRoadCheck(mm, T, { road: main.id, t: 0.5 }, { road: par.id, t: 0.5 }).error));
		assert.ok(a && !ME.lotBaseRoadCheck(mm, T, a.id, { road: main.id, t: 0.5 }).error, '一端在节点、一端在路中间');
		// 四条边都不沿着路的地块：导出时警告(占位分区不警告)。
		const lone = ME.addLot(mm, free.id, ME.addNode(mm, 30, 60).id, 10, 'AREA_RESIDENCE_HIGH');
		assert.ok(ME.exportRoadnet(mm, T).warnings.some((w) => w.includes('没有任何一条边沿着路')));
		lone.area = 'AREA_PLACEHOLDER';
		assert.ok(!ME.exportRoadnet(mm, T).warnings.some((w) => w.includes('没有任何一条边沿着路')));
	}
}
console.log('test_lots OK');
