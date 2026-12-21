// node tests/reexport.js <x.roadnet> [<y.roadnet> ...]
// 不开界面，把 .roadnet 用当前的导出器重新导出一遍(source 升到当前版本、output 重新生成)，原地覆盖。同目录要有同名的 .terrain。
// 导出格式或导出逻辑变了之后，用它把仓库里的地图刷新一遍(约定：格式变了就重新生成，游戏侧不写旧格式回退)。
const fs = require('fs'), path = require('path');
const ME = require('../core');
let failed = 0;
for (const file of process.argv.slice(2)) {
	try {
		const terrainPath = file.replace(/\.roadnet$/, '.terrain');
		const buf = fs.readFileSync(terrainPath);
		const terrain = ME.readTerrain(buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength));
		const model = ME.migrateModel(ME.readRoadnet(fs.readFileSync(file, 'utf8')).source);
		ME.refreshGreenAdjacency(model);
		const { output, warnings } = ME.exportRoadnet(model, terrain);
		fs.writeFileSync(file, ME.writeRoadnet(model, output));
		console.log(`${path.basename(file)}: ${output.roads.length} 段路, ${output.lots.length} 块地, ${output.greens.length} 个绿化区, ${warnings.length} 条警告`);
		for (const w of warnings) console.log('    ' + w);
	} catch (e) { failed++; console.error(`${file}: 失败 ${e.message}`); }
}
process.exit(failed ? 1 : 0);
