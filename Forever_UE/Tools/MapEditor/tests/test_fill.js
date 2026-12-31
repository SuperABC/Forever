// node tests/test_fill.js —— 绿化填充(core/fill.js)和绿化区相邻地块(core/greens.js greenAdjacency)。
const assert = require('assert');
const ME = require('../core');
const terrain = new ME.Terrain(256, 256);
const near = (a, b, eps) => Math.abs(a - b) <= (eps === undefined ? 1e-3 : eps);
const hasPoint = (pts, x, y, eps) => pts.some((p) => near(p[0], x, eps) && near(p[1], y, eps));

// 路网围成"上底窄、下底宽"的梯形；上底那条路下面放一块进深小于梯形高的地块。默认车道=双向2车道+两侧人行道，路宽2、半宽1。
function trapezoid() {
	const m = ME.newModel(256, 256);
	const road = (a, b) => { const r = ME.addRoad(m, { a, b }); assert.ok(!r.error, r.error); return r.road; };
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	const P = [[110, 100], [130, 100], [140, 140], [100, 140]];   // 左上、右上、右下、左下
	const roads = [];
	for (let i = 0; i < 4; i++) roads.push(road(at(...P[i]), at(...P[(i + 1) % 4])));
	const nw = ME.pickNode(m, 110, 100, 0.2), ne = ME.pickNode(m, 130, 100, 0.2);
	return { m, roads, nw, ne };
}

// ---- 用户举的例子：梯形 − 以上底为沿路边的矩形地块 ----
{
	const { m, nw, ne } = trapezoid();
	assert.strictEqual(ME.roadWidth(m.roads[0]), 2);
	const lot = ME.addLot(m, nw.id, ne.id, 15, 'AREA_RESIDENCE_HIGH');
	const corners = ME.lotCorners(m, lot);
	assert.ok(corners.some((c) => near(c[1], 115)), '地块应该朝梯形里面伸15');
	ME.touch();
	const res = ME.fillGreenAt(m, 120, 130);
	assert.ok(!res.error, res.error);
	const pts = res.pts;
	assert.ok(ME.greenSignedArea(pts) > 0);
	assert.ok(!ME.ringSelfIntersects(pts));
	// 顶点在路边往路里伸0.5m(ROAD_OVERLAP)，而不是路中心：下底那条路中心 y=140，路边 y=139，伸进去到 139.05；地块下边 y=115。
	assert.ok(pts.every((p) => p[1] <= 139.05 + 1e-3), '下边界应该在路边往里0.5m(y=139.05)，不能到路中心');
	assert.ok(pts.some((p) => near(p[1], 139.05, 0.02)), '应该有顶点落在下底路边往里0.5m的线上(圆角外扩+化简，差1~2cm)');
	assert.ok(hasPoint(pts, 110, 115) && hasPoint(pts, 130, 115), '地块的两个下角点应该是多边形顶点');
	assert.ok(ME.pointInRing(120, 130, pts));
	assert.ok(!ME.pointInRing(120, 110, pts), '地块里面不属于绿化');
	assert.ok(!ME.pointInRing(120, 139.5, pts), '路面不属于绿化');
	// 面积：梯形(路边为界)减地块。粗算：地块下方 y∈[115,139] 的梯形条 + 地块两侧的窄条，应在合理范围内。
	assert.ok(res.area > 600 && res.area < 1000, '面积 ' + res.area);
	assert.ok(pts.length <= 12, '化简后顶点数应该很少，实际 ' + pts.length);
	// 相邻地块：贴着地块的3条边(下边、左右两侧在梯形内的部分)都记这块地，其余是null。
	const green = ME.addGreen(m, pts, '');
	const adj = ME.greenAdjacency(m, green);
	assert.strictEqual(adj.length, pts.length);
	assert.ok(adj.filter((v) => v === lot.id).length >= 1, '至少贴着地块下边的那条边要记上地块');
	const bottomEdge = pts.findIndex((p, i) => { const q = pts[(i + 1) % pts.length]; return near(p[1], 115) && near(q[1], 115); });
	assert.ok(bottomEdge >= 0 && adj[bottomEdge] === lot.id, '地块下边那条边相邻的是这块地');
	assert.ok(adj.some((v) => v === null), '贴着路的边没有相邻地块');
	// 导出：greens[].lots 和 points 等长，值是 output.lots 下标。
	const out = ME.exportRoadnet(m, terrain).output;
	assert.strictEqual(out.greens.length, 1);
	assert.strictEqual(out.greens[0].lots.length, out.greens[0].points.length);
	assert.ok(out.greens[0].lots.includes(0) && out.greens[0].lots.includes(-1));
	// 已经填过的地方再点：点在绿化区上
	assert.ok(/不是空地/.test(ME.fillGreenAt(m, 120, 130).error));
}

// ---- 没有地块：就是梯形向里缩半个路宽 ----
{
	const { m } = trapezoid();
	const res = ME.fillGreenAt(m, 120, 120);
	assert.ok(!res.error, res.error);
	assert.ok(res.pts.length >= 4 && res.pts.length <= 8, '梯形内缩后(往路里伸时拐角是圆角，化简后多一两个点)顶点很少，实际 ' + res.pts.length);
	assert.ok(res.pts.some((p) => near(p[1], 100.95, 0.02)) && res.pts.some((p) => near(p[1], 139.05, 0.02)), '四边都往路里伸0.5m ' + JSON.stringify(res.pts));
}

// ---- 点在路上/地块上 ----
{
	const { m, nw, ne } = trapezoid();
	ME.addLot(m, nw.id, ne.id, 15, 'AREA_RESIDENCE_HIGH'); ME.touch();
	assert.ok(/不是空地/.test(ME.fillGreenAt(m, 120, 100.2).error));
	assert.ok(/不是空地/.test(ME.fillGreenAt(m, 120, 108).error));
}

// ---- 没围起来/超出范围上限：拒绝而不是卡死 ----
{
	const { m } = trapezoid();
	const outside = ME.fillGreenAt(m, 50, 50);   // 梯形外面是开放区域
	assert.ok(/没有被.*围起来|超出了范围上限/.test(outside.error), outside.error);
	const small = ME.fillGreenAt(m, 120, 120, { range: 5 });   // 范围上限比梯形小
	assert.ok(/超出了范围上限/.test(small.error), small.error);
	// 硬上限
	const t0 = Date.now();
	ME.fillGreenAt(m, 50, 50, { range: 1e9 });
	assert.ok(Date.now() - t0 < 2000);
}

// ---- 地图边界也算边界：路贴着地图一角围出的三角形 ----
{
	const m = ME.newModel(256, 256);
	const r = ME.addRoad(m, { a: { x: 0, y: 30, extern: true }, b: { x: 30, y: 0, extern: true } });
	assert.ok(!r.error, r.error);
	const res = ME.fillGreenAt(m, 5, 5);
	assert.ok(!res.error, res.error);
	assert.ok(hasPoint(res.pts, 0, 0), '地图角点是顶点');
}

// ---- 中间有孤立地块(带洞)：拒绝并指出是谁 ----
{
	const { m } = trapezoid();
	// 梯形中间一条孤立的短路，路下挂一块地：这块地不挨着外圈
	const r = ME.addRoad(m, { a: { x: 115, y: 120 }, b: { x: 125, y: 120 } });
	assert.ok(!r.error, r.error);
	const res = ME.fillGreenAt(m, 120, 132);
	assert.ok(/孤立/.test(res.error), res.error);
	assert.ok(res.refs && res.refs.length === 1);
}

// ---- 弯路：路边被折线化，顶点数受控，且不压到路面 ----
{
	const m = ME.newModel(256, 256);
	const road = (a, b, ctrl) => { const r = ME.addRoad(m, { a, b, ctrl }); assert.ok(!r.error, r.error); };
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	road(at(100, 100), at(160, 100), [130, 70]);   // 上边是一条向上拱的弯路
	road(at(160, 100), at(160, 140));
	road(at(160, 140), at(100, 140));
	road(at(100, 140), at(100, 100));
	const res = ME.fillGreenAt(m, 130, 120);
	assert.ok(!res.error, res.error);
	assert.ok(res.pts.length > 6 && res.pts.length < 40, '弯路边的顶点数 ' + res.pts.length);
	// 每个顶点离弯路中心线至少 半宽-0.5m(往路里伸的)-容差；贴着弯路的那些顶点确实伸进了路里
	const curve = m.roads[0];
	for (const p of res.pts) assert.ok(ME.nearestOnRoad(m, curve, p[0], p[1]).dist >= 1 - 0.05 - 0.06, '顶点伸进弯路太多了');
	assert.ok(res.pts.filter((p) => ME.nearestOnRoad(m, curve, p[0], p[1]).dist < 0.99).length >= 3, '贴着弯路的顶点要伸进路里');
}

// ---- 相邻地块：手画的绿化区，一条边贴着两块地时取重叠最长的；离得远的不算 ----
{
	const { m, nw, ne } = trapezoid();
	const lot = ME.addLot(m, nw.id, ne.id, 15, 'AREA_RESIDENCE_HIGH'); ME.touch();
	const g = ME.addGreen(m, [[110, 115], [130, 115], [130, 125], [110, 125]], '');
	const adj = ME.greenAdjacency(m, g);
	assert.deepStrictEqual(adj, [lot.id, null, null, null]);
	const far = ME.addGreen(m, [[110, 115.5], [130, 115.5], [130, 125], [110, 125]], '');   // 离地块下边0.5(5m)，不算贴着
	assert.deepStrictEqual(ME.greenAdjacency(m, far), [null, null, null, null]);
	const short = ME.addGreen(m, [[100, 115], [112, 115], [112, 125], [100, 125]], '');     // 上边只有2/12贴着地块，不到一半
	assert.strictEqual(ME.greenAdjacency(m, short)[0], null);
	ME.refreshGreenAdjacency(m);
	assert.deepStrictEqual(g.adj, [lot.id, null, null, null]);
	// 顺时针画的绿化区导出时顶点反转，lots跟着重排
	const cw = ME.addGreen(m, [[110, 125], [130, 125], [130, 115], [110, 115]], '');        // 边2 = (130,115)->(110,115) 贴着地块
	assert.strictEqual(ME.greenAdjacency(m, cw)[2], lot.id);
	const out = ME.exportRoadnet(m, terrain).output;
	const og = out.greens[out.greens.length - 1];
	const k = og.lots.indexOf(0);
	assert.ok(k >= 0);
	const p = og.points[k], q = og.points[(k + 1) % og.points.length];
	assert.ok(near(p[1], 115) && near(q[1], 115), '反转后记着地块的那条边仍然是贴着地块的那条');
}

// ---- 地块外矩形压着半条路：不管地块的角点是顺时针还是逆时针排的，重叠的那一条都不能被当成空地 ----
// (以前障碍物多边形绕向不统一，并集按非零环绕数算，绕向相反的两个多边形重叠的地方互相抵消，填出来的边界就伸进了地块里。)
const flipAreas = [];
for (const flip of [false, true]) {
	const { m, nw, ne } = trapezoid();
	// flip：把基准点倒过来、进深取负，矩形一样，角点绕向相反。
	const lot = flip ? ME.addLot(m, ne.id, nw.id, -15, 'AREA_RESIDENCE_HIGH') : ME.addLot(m, nw.id, ne.id, 15, 'AREA_RESIDENCE_HIGH');
	ME.touch();
	assert.ok(ME.lotCorners(m, lot).some((c) => near(c[1], 115)));
	assert.ok(/不是空地/.test(ME.fillGreenAt(m, 120, 100.5).error || ''), '地块和路重叠的那一条(路中心到路边)不是空地 flip=' + flip);
	const res = ME.fillGreenAt(m, 120, 130);
	assert.ok(!res.error, res.error);
	for (const [x, y] of [[120, 108], [112, 102], [128, 102], [120, 114.5]]) assert.ok(!ME.pointInRing(x, y, res.pts), `边界不能伸进地块里 (${x},${y}) flip=${flip}`);
	flipAreas.push(res.area);
}
assert.ok(near(flipAreas[0], flipAreas[1], 1e-6), '角点绕向不影响结果 ' + flipAreas);

// ---- 没有路的边上手动留了缩进：那一条不属于地块，可以填，绿化区贴着的是缩进后的边 ----
{
	const { m, nw, ne } = trapezoid();
	const lot = ME.addLot(m, nw.id, ne.id, 15, 'AREA_RESIDENCE_HIGH');
	ME.touch();
	const info = ME.describeLot(m, lot, ME.roadPieceMap(m, { height: () => 0 }));
	const south = info.directions.findIndex((d, i) => { const e = info.ordered.edges[i]; return near(e[0][1], 115) && near(e[1][1], 115); });
	assert.ok(south >= 0 && !info.directions[south].road);
	lot.margin[south] = 2;   // 朝梯形里面的那条边(y=115，没有路)往回缩2 → 画出来的地块下边在 y=113
	const rect = ME.lotRects(m)[0];
	assert.ok(rect.corners.some((c) => near(c[1], 113)) && rect.corners.every((c) => c[1] <= 113 + 1e-9), JSON.stringify(rect.corners));
	const res = ME.fillGreenAt(m, 120, 114);   // 点在缩进的那一条上
	assert.ok(!res.error, res.error);
	assert.ok(hasPoint(res.pts, 110, 113) && hasPoint(res.pts, 130, 113), '顶点在缩进后的两个角上 ' + JSON.stringify(res.pts));
	assert.ok(/不是空地/.test(ME.fillGreenAt(m, 120, 112).error || ''), '缩进后的矩形里面仍然是地块');
	const g = ME.addGreen(m, res.pts, '');
	const adj = ME.greenAdjacency(m, g);
	const k = res.pts.findIndex((p, i) => { const q = res.pts[(i + 1) % res.pts.length]; return near(p[1], 113) && near(q[1], 113); });
	assert.ok(k >= 0 && adj[k] === lot.id, '贴着缩进后那条边的绿化边，相邻的是这块地');
}

// ---- 两块地只共用一个角：两片空地之间只靠一个点连着，各填各的，不能报"太细碎" ----
{
	const m = ME.newModel(256, 256);
	const road = (a, b) => { const r = ME.addRoad(m, { a, b }); assert.ok(!r.error, r.error); return r.road; };
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	// 方框 100..140，上边在中点(120,100)有个节点、下边在(120,140)有个节点。
	road(at(100, 100), at(120, 100)); road(at(120, 100), at(140, 100)); road(at(140, 100), at(140, 140));
	road(at(140, 140), at(120, 140)); road(at(120, 140), at(100, 140)); road(at(100, 140), at(100, 100));
	const id = (x, y) => ME.pickNode(m, x, y, 0.2).id;
	// 左上一块(100..120 × 100..120)、右下一块(120..140 × 120..140)：只在(120,120)碰一个角。
	ME.addLot(m, id(100, 100), id(120, 100), 20, 'AREA_RESIDENCE_HIGH');
	ME.addLot(m, id(140, 140), id(120, 140), 20, 'AREA_RESIDENCE_HIGH');
	ME.touch();
	const a = ME.fillGreenAt(m, 130, 110), b = ME.fillGreenAt(m, 110, 130);
	assert.ok(!a.error, a.error); assert.ok(!b.error, b.error);
	assert.ok(!ME.ringSelfIntersects(a.pts) && !ME.ringSelfIntersects(b.pts));
	// 右上那片：x 120..139.05(路边往里0.5m)，y 100.95..120。地块角和路相接的地方往路里伸时会多出不到0.5m的一小块(在路面上)，所以边界放宽0.05。
	assert.ok(a.pts.every((p) => p[0] >= 120 - 0.05 - 1e-3 && p[1] <= 120 + 0.05 + 1e-3), JSON.stringify(a.pts));
	assert.ok(near(a.area, 19.05 * 19.05, 0.5), '面积 ' + a.area);
	assert.ok(b.pts.every((p) => p[0] <= 120 + 0.05 + 1e-3 && p[1] >= 120 - 0.05 - 1e-3), JSON.stringify(b.pts));
}

// ---- 路拐弯的外侧：路面带只画到节点，外侧缺的那个角由 junctionKites 补上，填充的边界在补角的外沿 ----
{
	const m = ME.newModel(256, 256);
	// L形：(100,100)→(140,100)→(140,140)，拐点在右上角。默认路宽2。
	const r1 = ME.addRoad(m, { a: { x: 100, y: 100 }, b: { x: 140, y: 100 } }).road;
	ME.addRoad(m, { a: { node: r1.b }, b: { x: 140, y: 140 } });
	const kites = ME.junctionKites(m, ME.nodeOf(m, r1.b));
	assert.strictEqual(kites.length, 1);
	assert.ok(hasPoint(kites[0].pts, 141, 99), '补角的尖在拐弯外侧两条路边线的交点上 ' + JSON.stringify(kites[0].pts));
	assert.strictEqual(ME.junctionKites(m, ME.nodeOf(m, r1.a)).length, 0, '只连着一条路的节点没有补角');
	// 再围上外面一圈，让拐弯外侧成为一片封闭的空地：(90,90)-(150,90)-(150,150)... 只测拐角处的形状，用范围小一点的填充。
	const ring = [[100, 100], [100, 80], [160, 80], [160, 140], [140, 140]];
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	for (let i = 0; i + 1 < ring.length; i++) ME.addRoad(m, { a: at(...ring[i]), b: at(...ring[i + 1]) });
	ME.touch();
	const res = ME.fillGreenAt(m, 150, 90);
	assert.ok(!res.error, res.error);
	assert.ok(hasPoint(res.pts, 140.95, 99.05, 0.02), '空地的内角顶点在拐弯外侧的尖上(141,99)往路里伸0.5m的地方，不是缺一块 ' + JSON.stringify(res.pts));
}
// ---- 斜路和地块边夹的尖角：合缝时尖角会被削掉，扩回时要和原始空地求交把它补回来(以前会在尖角处留下几米到十几米长的缝) ----
for (const deg of [4, 8, 15, 30]) {
	const m = ME.newModel(256, 256);
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	const road = (a, b) => { const r = ME.addRoad(m, { a, b }); assert.ok(!r.error, r.error); return r.road; };
	road(at(90, 100), at(120, 100)); road(at(120, 100), at(160, 100));
	road(at(160, 100), at(160, 160)); road(at(160, 160), at(90, 160)); road(at(90, 160), at(90, 100));
	// 斜路从顶上横路 x=119.6 处往南、往西偏 deg 度：东边线和地块西边(x=120)在地块北边下面一点相交，夹出一个尖角。
	const tan = Math.tan(deg * Math.PI / 180);
	road(at(119.6, 100), at(119.6 - tan * 60, 160));
	ME.addLot(m, ME.pickNode(m, 120, 100, 0.2).id, ME.pickNode(m, 160, 100, 0.2).id, 40, 'AREA_RESIDENCE_HIGH');
	ME.touch();
	const res = ME.fillGreenAt(m, 125, 150);
	assert.ok(!res.error, res.error);
	assert.ok(!ME.ringSelfIntersects(res.pts));
	// 斜路东边线(中心线偏半宽1)和 x=120 的交点。往路里伸是"离绿化区0.5m以内的路面"(圆角)，贴着地块西边的最高点还在这个尖上：
	// 尖角不会沿角平分线往路里扎(那样会一直扎到路中间)。
	const tipY = 100 + (119.6 + 1 / Math.cos(deg * Math.PI / 180) - 120) / tan;
	const top = Math.min(...res.pts.filter((p) => near(p[0], 120, 0.01)).map((p) => p[1]));
	assert.ok(top > tipY - 0.055 && top < tipY + 0.02, `${deg}度的尖角要补到 y=${tipY.toFixed(3)}，实际 ${top}`);
}
// ---- 收尾时在地块角点处补顶点：要补到离角点最近的那条边上 ----
// 细长尖角(路边和地块边夹的)里两条边离地块角点都不到3cm，以前补到了先遇到的那条(路边)上，结果边界自相交、整块被拒绝(small 地图上 (149.55,34.71) 那条缝)。
{
	const outline = [[148.2613, 35.2453], [148.113, 33.989], [155.838, 33.78], [161.177, 33.636], [161.375, 33.631], [161.553, 33.629]];
	const corner = [161.2981, 33.6609];   // 地块角点：在闭合边 (161.553,33.629)->(148.2613,35.2453) 上，离路边那条边也不到3cm
	const pts = ME.fillFinishRing(outline, [corner], false);
	assert.ok(!ME.ringSelfIntersects(pts), '补完角点不能自相交 ' + JSON.stringify(pts));
	const k = pts.findIndex((p) => near(p[0], corner[0], 1e-6) && near(p[1], corner[1], 1e-6));
	assert.ok(k >= 0, '角点要补成顶点');
	const prev = pts[(k + pts.length - 1) % pts.length], next = pts[(k + 1) % pts.length];
	assert.ok((near(prev[0], 161.553) && near(next[0], 148.2613)) || (near(next[0], 161.553) && near(prev[0], 148.2613)), '角点补在闭合边上 ' + JSON.stringify(pts));
}
// ---- 往路里伸只能伸0.5m：任何顶点都不能在路面里扎得比路边深0.5m以上(以前斜接外扩会让尖角沿角平分线一直扎到路中间) ----
// 顺便测路口面：宽路(3宽)的尽头接一条窄路(2宽)、夹角小于180度，交接处内侧的缺口是路口，不是空地。
function maxRoadDepth(m, pts) {
	let worst = 0;
	for (const p of pts) for (const r of m.roads) {
		const hit = ME.nearestOnRoad(m, r, p[0], p[1]);
		if (hit.t > 1e-4 && hit.t < 1 - 1e-4) worst = Math.max(worst, ME.roadWidth(r) / 2 - hit.dist);
	}
	for (const p of pts) for (const n of m.nodes) {
		const hull = ME.junctionHull(m, n);
		if (hull && ME.pointInRing(p[0], p[1], hull.pts)) {
			// 路口面里：离路口面边界的距离就是扎进去的深度
			let d = Infinity;
			for (let i = 0; i < hull.pts.length; i++) d = Math.min(d, ME.segDistance(hull.pts[i], hull.pts[(i + 1) % hull.pts.length], p[0], p[1]));
			worst = Math.max(worst, d);
		}
	}
	return worst;
}
{
	const m = ME.newModel(256, 256);
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	const road = (a, b, lanes) => { const r = ME.addRoad(m, { a, b }); assert.ok(!r.error, r.error); if (lanes) r.road.lanes = lanes; return r.road; };
	// 竖直的宽路从北往下到(120,140)结束，接一条往西南斜下去的窄路；外面一圈普通路围起来。
	road(at(120, 100), at(120, 140), [2, 0, 1, 2, 0, 1]);   // 宽3
	road(at(120, 140), at(105, 170));                        // 宽2
	road(at(90, 100), at(120, 100)); road(at(120, 100), at(150, 100)); road(at(150, 100), at(150, 170));
	road(at(150, 170), at(105, 170)); road(at(105, 170), at(90, 170)); road(at(90, 170), at(90, 100));
	ME.touch();
	assert.ok(ME.junctionHull(m, ME.pickNode(m, 120, 140, 0.2)), '宽窄两条路相接的节点有路口面');
	const res = ME.fillGreenAt(m, 100, 130);
	assert.ok(!res.error, res.error);
	const depth = maxRoadDepth(m, res.pts);
	assert.ok(depth <= 0.05 + 0.01, '顶点扎进路面/路口 ' + depth.toFixed(3) + '(最多0.05) ' + JSON.stringify(res.pts));
}
for (const deg of [4, 8, 15, 30]) {
	const m = ME.newModel(256, 256);
	const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
	const road = (a, b) => { const r = ME.addRoad(m, { a, b }); assert.ok(!r.error, r.error); return r.road; };
	road(at(90, 100), at(120, 100)); road(at(120, 100), at(160, 100));
	road(at(160, 100), at(160, 160)); road(at(160, 160), at(90, 160)); road(at(90, 160), at(90, 100));
	road(at(119.6, 100), at(119.6 - Math.tan(deg * Math.PI / 180) * 60, 160));
	ME.addLot(m, ME.pickNode(m, 120, 100, 0.2).id, ME.pickNode(m, 160, 100, 0.2).id, 40, 'AREA_RESIDENCE_HIGH');
	ME.touch();
	const res = ME.fillGreenAt(m, 125, 150);
	assert.ok(!res.error, res.error);
	const depth = maxRoadDepth(m, res.pts);
	assert.ok(depth <= 0.05 + 0.01, `${deg}度：顶点扎进路面 ${depth.toFixed(3)}(最多0.05)`);
}
console.log('test_fill OK');
