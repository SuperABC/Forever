// node tests/make_bundle.js <输出.html> [--load <x.terrain> <x.roadnet>] [--test]
// 把 map_editor.html 引用的脚本全部内联成一个单文件页面(开发自测用：有些内嵌浏览器打不开多文件的 file:// 页面)。
// --load 把一份地形+路网内嵌进去，页面打开后自动载入(自测用)。
// 平时直接用 Chrome/Edge 打开 map_editor.html 即可，不需要这个。
const fs = require('fs'), path = require('path');
const out = process.argv[2];
if (!out) { console.error('用法: node tests/make_bundle.js <输出.html> [--load <x.terrain> <x.roadnet>] [--test]'); process.exit(1); }
const root = path.join(__dirname, '..');
let html = fs.readFileSync(path.join(root, 'map_editor.html'), 'utf8');
let count = 0;
html = html.replace(/<script src="([^"]+)"><\/script>/g, (all, src) => {
	const code = fs.readFileSync(path.join(root, src), 'utf8').replace(/<\/script/gi, '<\\/script');
	count++;
	return `<script>/* ${src} */\n${code}\n</script>`;
});
const li = process.argv.indexOf('--load');
if (li > 0) {
	const terrain = fs.readFileSync(process.argv[li + 1]).toString('base64'), roadnet = fs.readFileSync(process.argv[li + 2], 'utf8');
	const loader = 'UI.loadTerrain(buf); UI.loadRoadnet(text); UI.fitView();';
	const code = "window.addEventListener('load', () => { const bin = atob(" + JSON.stringify(terrain) + "); const u8 = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i); const buf = u8.buffer; const text = " + JSON.stringify(roadnet).replace(/<\/script/gi, '<\\/script') + "; " + loader + " });";
	html = html.replace('</body>', () => '<script>' + code + '</script>\n</body>');
}
// --test：附上 tests/ui_harness.js(合成事件驱动界面的小工具)
if (process.argv.includes('--test')) html = html.replace('</body>', () => '<script>' + fs.readFileSync(path.join(__dirname, 'ui_harness.js'), 'utf8') + '</script>\n</body>');
fs.mkdirSync(path.dirname(path.resolve(out)), { recursive: true });
fs.writeFileSync(out, html);
console.log(`内联了 ${count} 个脚本 → ${out} (${(fs.statSync(out).size / 1024).toFixed(0)} KB)`);
