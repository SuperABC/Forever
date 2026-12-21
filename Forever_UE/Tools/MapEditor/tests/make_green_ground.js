// node tests/make_green_ground.js [输出目录] —— 生成"绿化区地面跟随相邻地块"测试用的地图(256x256，平地)：
//   街区A：方框路 x100..160 × y100..150，北边在 x=130 处拆成两段。北边贴着两块地：西边一块住宅(进深20)、东边一块工业(进深14)，
//          两块地下面剩下的空地用"填充"围成一个绿化区——它的上边贴着两块地(而且一块深一块浅，中间有个台阶)，其余几条边贴着路。
//          这个绿化区里面有一小片抬高的坡地(不可建设)，游戏里那一片不铺地面。
//   街区B：方框路 x180..220 × y100..140，里面没有地，整个填成绿化区：四周只有路，没有相邻材质，用绿化mod的默认材质。
//   两个绿化区都指定 green_park(它会铺地面)。地块里放什么建筑由游戏按分区权重随机定。
// 输出 green_ground.terrain / green_ground.roadnet，供 CoreTest 的 green_ground 套件。
const fs = require('fs');
const path = require('path');
const ME = require('../core');
const outDir = process.argv[2] || path.join(__dirname, '..', 'samples');
fs.mkdirSync(outDir, { recursive: true });

const W = 256, H = 256;
const t = new ME.Terrain(W, H);
// 街区A绿化区里的坡地：格子 x145..147 × y136..138 抬到2(它和外面一圈邻居都变成不可建设)。离路和地块都远。
t.beginStroke();
for (let y = 136; y <= 138; y++) for (let x = 145; x <= 147; x++) t.setHeight(y * W + x, 2);
t.endStroke();

const m = ME.newModel(W, H);
const ctx = { height: (x, y) => t.sampleHeight(x, y) };
const at = (x, y) => { const n = ME.pickNode(m, x, y, 0.2); return n ? { node: n.id } : { x, y }; };
const road = (a, b) => { const r = ME.addRoad(m, { a, b }, ctx); if (r.error) throw new Error(r.error); return r.road; };
const ring = (pts) => { for (let i = 0; i < pts.length; i++) road(at(...pts[i]), at(...pts[(i + 1) % pts.length])); };

ring([[100, 100], [130, 100], [160, 100], [160, 150], [100, 150]]);
ring([[180, 100], [220, 100], [220, 140], [180, 140]]);
const id = (x, y) => ME.pickNode(m, x, y, 0.2).id;
ME.addLot(m, id(100, 100), id(130, 100), 20, 'AREA_RESIDENCE_HIGH');
ME.addLot(m, id(130, 100), id(160, 100), 14, 'AREA_INDUSTRY_MIDDLE');
ME.touch();

for (const [x, y] of [[115, 140], [200, 120]]) {
	const res = ME.fillGreenAt(m, x, y);
	if (res.error) throw new Error(`(${x},${y}) 填充失败：${res.error}`);
	ME.addGreen(m, res.pts, 'green_park');
}
ME.refreshGreenAdjacency(m);

const { output, warnings } = ME.exportRoadnet(m, t);
if (warnings.length) console.log('warnings:', warnings.map(String));
if (output.lots.length !== 2 || output.greens.length !== 2) throw new Error('green_ground导出不对: ' + JSON.stringify({ lots: output.lots.length, greens: output.greens.length }));
const adjacent = output.greens.map((g) => g.lots.filter((v) => v >= 0).length);
if (!(adjacent[0] > 0) || adjacent[1] !== 0) throw new Error('相邻地块不对: ' + JSON.stringify(output.greens.map((g) => g.lots)));
fs.writeFileSync(path.join(outDir, 'green_ground.terrain'), Buffer.from(ME.writeTerrain(t)));
fs.writeFileSync(path.join(outDir, 'green_ground.roadnet'), ME.writeRoadnet(m, output));
console.log('green_ground', output.roads.length, 'roads,', output.lots.length, 'lots, greens', JSON.stringify(output.greens.map((g) => ({ points: g.points.length, lots: g.lots }))));
