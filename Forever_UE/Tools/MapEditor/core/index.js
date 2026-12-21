// Node 入口：按依赖顺序加载全部core模块(浏览器里由 map_editor.html 的 <script> 标签按同样顺序加载)。
// 用法：const ME = require('../core');
const ORDER = ['model', 'terrain', 'io', 'roadnet', 'lanes', 'lots', 'greens', 'transit', 'busline', 'fill', 'snap'];
const fs = require('fs'), path = require('path');
if (!globalThis.ClipperLib) {
	try { globalThis.ClipperLib = require('../vendor/clipper.js'); } catch (e) { /* 没有Clipper时只有绿化填充用不了 */ }
}
for (const name of ORDER) {
	const file = path.join(__dirname, name + '.js');
	if (fs.existsSync(file)) require(file);
}
module.exports = globalThis.ME;
module.exports.CORE_ORDER = ORDER;
