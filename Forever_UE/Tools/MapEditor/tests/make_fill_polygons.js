// node tests/make_fill_polygons.js [输出文件] —— 在仓库里的 small/large 地图上网格采样绿化"填充"，把填出来的多边形(去重后)
// 写成 samples/fill_polygons.json：[[[x,y],...], ...]，地图单位。CoreTest 的 polygon 套件拿它们当"真实形状"测三角剖分
// (弯路的路边折线、相邻地块的角点、几乎共线的点……都是手写形状里很难凑出来的)。地图或填充算法改了之后重新生成。
// 每张地图采三遍：原样、去掉地块(整个街区以路边为界)、去掉地块和绿化区，形状更多。
const fs = require('fs');
const path = require('path');
const ME = require('../core');

const out = process.argv[2] || path.join(__dirname, '..', 'samples', 'fill_polygons.json');
const maps = [['small', 3], ['large', 8]];   // 地图名、采样间距(element)
const LIMIT = 600;

const seen = new Set(), polygons = [];
for (const [name, step] of maps) {
	const file = path.join(__dirname, '..', '..', '..', 'Resource', 'Mod', 'Basic', name + '.roadnet');
	const base = ME.migrateModel(ME.readRoadnet(fs.readFileSync(file, 'utf8')).source);
	let count = 0;
	for (const variant of ['原样', '去掉地块', '去掉地块和绿化区']) {
		const model = ME.cloneModel(base);
		if (variant !== '原样') model.lots = [];
		if (variant === '去掉地块和绿化区') model.greens = [];
		ME.touch();
		for (let y = step / 2; y < model.mapH; y += step) {
			for (let x = step / 2; x < model.mapW; x += step) {
				const res = ME.fillGreenAt(model, x, y, { range: 60 });
				if (res.error) continue;
				// 同一片空地会被很多采样点填到：按顶点数+面积去重。
				const key = res.pts.length + ':' + res.area.toFixed(4);
				if (seen.has(key)) continue;
				seen.add(key);
				polygons.push(res.pts.map((p) => [Math.round(p[0] * 1e6) / 1e6, Math.round(p[1] * 1e6) / 1e6]));
				count++;
			}
		}
	}
	console.log(`${name}: ${count} 个不同的填充多边形`);
}
polygons.splice(LIMIT);
fs.writeFileSync(out, JSON.stringify(polygons));
const verts = polygons.reduce((s, p) => s + p.length, 0);
console.log(`写出 ${polygons.length} 个多边形(共 ${verts} 个顶点，最多 ${Math.max(...polygons.map((p) => p.length))} 个) → ${out}`);
