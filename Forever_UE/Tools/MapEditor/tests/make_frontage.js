// node tests/make_frontage.js [输出目录] —— 生成"地块的一条边跨两段路"测试用的地图：平地上一个40x40方框路，
// 北边在中点(120,100)被一条往北出城的岔路拆成东西两段；一块占满方框的地，北边登记在西段名下；
// 沿北边放两个不指定id的预设(各10x10，游戏里按分区随机放一栋建筑)：一个正对西段(登记的那段)，一个正对东段。
// 另外在那条出城的岔路(长1000m)中段的东侧放一块地：沿路边只占这条路的一部分(y=40..70)，两个角点都落在路的中间、不在节点上；
// 上面一个不指定id的预设，正对岔路。
// 输出 frontage.terrain / frontage.roadnet，供 CoreTest 的 frontage 套件(建筑接路点要落在正对着的那段路上)。
const fs = require('fs');
const path = require('path');
const ME = require('../core');
const outDir = process.argv[2] || path.join(__dirname, '..', 'samples');
fs.mkdirSync(outDir, { recursive: true });

const t = new ME.Terrain(256, 256);
const m = ME.newModel(256, 256);
const P = [[100, 100], [120, 100], [140, 100], [140, 140], [100, 140]];
const ids = P.map((p) => ME.addNode(m, p[0], p[1], false, 0).id);
const road = (a, b) => { const r = ME.addRoad(m, { a, b }); if (r.error) throw new Error(r.error); return r.road; };
const west = road({ node: ids[0] }, { node: ids[1] }), east = road({ node: ids[1] }, { node: ids[2] });
road({ node: ids[2] }, { node: ids[3] }); road({ node: ids[3] }, { node: ids[4] }); road({ node: ids[4] }, { node: ids[0] });
const out = road({ x: 120, y: 0, extern: true }, { node: ids[1] });   // 往北出城的岔路：把北边拆成两段，不伸进地块

const lot = ME.addLot(m, ids[0], ids[2], 40, 'AREA_RESIDENCE_HIGH');
if (!lot || lot.error) throw new Error('地块建不出来: ' + (lot && lot.error));
lot.frontRoad = [null, null, west.id, null];   // 北边(方向2)登记在西段名下
ME.addPreset(m, lot, 2, { x0: 2, x1: 12, y0: 0, y1: 10 });    // 正对西段
ME.addPreset(m, lot, 2, { x0: 26, x1: 36, y0: 0, y1: 10 });   // 正对东段

// 只占岔路一部分的地块：基准点是路中间的点 {road, t}。岔路从(120,0)到(120,100)，t=0.4/0.7 → y=40/70；进深取负=往东伸20。
const chk = ME.lotBaseRoadCheck(m, t, { road: out.id, t: 0.4 }, { road: out.id, t: 0.7 });
if (chk.error) throw new Error('只占一部分的地块建不出来: ' + chk.error);
const part = ME.addLot(m, { road: out.id, t: 0.4 }, { road: out.id, t: 0.7 }, -20, 'AREA_RESIDENCE_HIGH');
ME.touch();
const partInfo = ME.describeLot(m, part, ME.roadPieceMap(m, { height: () => 0 }));
const partDir = partInfo.directions.findIndex((d) => d.road === out);
if (partDir < 0 || partInfo.directions.filter((d) => d.road).length !== 1) throw new Error('只占一部分的地块应该正好有一条边沿着岔路: ' + partInfo.directions.map((d) => d.name + (d.road ? d.road.id : '-')).join(' '));
ME.addPreset(m, part, partDir, ME.rectFromEdge({ x0: 0, y0: 0, x1: 19, y1: 30 }, partDir, 10, 20, 10));   // 贴着沿路的那条边，沿路10..20，进深10

const { output, warnings } = ME.exportRoadnet(m, t);
if (warnings.length) console.log('warnings:', warnings.map(String));
const north = output.lots[0].boundary['2'] !== undefined ? output.lots[0].boundary['2'] : output.lots[0].boundary[2];
if (output.lots.length !== 2 || output.presets.length !== 3 || north === undefined || Object.keys(output.lots[1].boundary).length !== 1) throw new Error('frontage导出不对: ' + JSON.stringify(output.lots) + JSON.stringify(output.presets));
fs.writeFileSync(path.join(outDir, 'frontage.terrain'), Buffer.from(ME.writeTerrain(t)));
fs.writeFileSync(path.join(outDir, 'frontage.roadnet'), ME.writeRoadnet(m, output));
console.log('frontage', output.roads.length, 'roads, boundary', JSON.stringify(output.lots.map((l) => l.boundary)), 'presets', JSON.stringify(output.presets));
