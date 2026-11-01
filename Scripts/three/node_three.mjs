// 在 Node 里用仓库自带的 three.js（Scripts/three/vendor，r180，MIT）：把裸模块名 'three' 指到本地文件，
// 再补上 GLTFExporter 要用的浏览器接口 FileReader（Node 有 Blob、没有 FileReader）。
// 计划 DevDocs/5-Flow/Plans/_Done/低模地图美术.md M-1。先 import 这个文件，再动态 import 其余用到 three 的模块。
import { registerHooks } from 'node:module';
import { pathToFileURL } from 'node:url';
import path from 'node:path';

const VENDOR = path.join(import.meta.dirname, 'vendor');

registerHooks({
	resolve(specifier, context, next) {
		if (specifier === 'three') {
			return { url: pathToFileURL(path.join(VENDOR, 'three.module.js')).href, shortCircuit: true };
		}
		// 画风重做的样张件（style/*.mjs）按网页的 importmap 写 'three/addons/…'
		if (specifier.startsWith('three/addons/')) {
			return { url: pathToFileURL(path.join(VENDOR, 'jsm', specifier.slice('three/addons/'.length))).href, shortCircuit: true };
		}
		return next(specifier, context);
	},
});

if (typeof globalThis.FileReader === 'undefined') {
	globalThis.FileReader = class {
		readAsArrayBuffer(blob) {
			blob.arrayBuffer().then((b) => { this.result = b; this.onload?.({ target: this }); this.onloadend?.({ target: this }); });
		}
		readAsDataURL(blob) {
			blob.arrayBuffer().then((b) => {
				this.result = `data:${blob.type || 'application/octet-stream'};base64,` + Buffer.from(b).toString('base64');
				this.onload?.({ target: this }); this.onloadend?.({ target: this });
			});
		}
	};
}
