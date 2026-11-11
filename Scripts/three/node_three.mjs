// 在 Node 里用仓库自带的 three.js（Scripts/three/vendor，r180，MIT）：把裸模块名 'three' 指到本地文件，
// 再补上 GLTFExporter 要用的浏览器接口 FileReader（Node 有 Blob、没有 FileReader）。
// 计划 DevDocs/5-Flow/Plans/_Done/低模地图美术.md M-1。先 import 这个文件，再动态 import 其余用到 three 的模块。
import * as nodeModule from 'node:module';
import { pathToFileURL } from 'node:url';
import path from 'node:path';

const VENDOR = path.join(import.meta.dirname, 'vendor');
const THREE_URL = pathToFileURL(path.join(VENDOR, 'three.module.js')).href, JSM_URL = pathToFileURL(path.join(VENDOR, 'jsm')).href + '/';

if (nodeModule.registerHooks) {   // Node 22.15 起
	nodeModule.registerHooks({
		resolve(specifier, context, next) {
			if (specifier === 'three') return { url: THREE_URL, shortCircuit: true };
			// 画风重做的样张件（style/*.mjs）按网页的 importmap 写 'three/addons/…'
			if (specifier.startsWith('three/addons/')) return { url: JSM_URL + specifier.slice('three/addons/'.length), shortCircuit: true };
			return next(specifier, context);
		},
	});
} else {   // 本机便携版 Node 22.11 没有 registerHooks（2026-11-12）：走异步的 register，钩子写成 data: 模块
	const hook = `export async function resolve(s, c, next) {
		if (s === 'three') return { url: ${JSON.stringify(THREE_URL)}, shortCircuit: true };
		if (s.startsWith('three/addons/')) return { url: ${JSON.stringify(JSM_URL)} + s.slice(13), shortCircuit: true };
		return next(s, c);
	}`;
	nodeModule.register('data:text/javascript,' + encodeURIComponent(hook));
}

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
