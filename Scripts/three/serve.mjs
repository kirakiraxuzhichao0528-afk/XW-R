// 模型预览页的本地静态服务器（只听本机回环地址，不连外网）：node Scripts/three/serve.mjs，打开 http://127.0.0.1:5196/preview.html
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const ROOT = import.meta.dirname;
const ARTGEN = path.resolve(ROOT, '..', '..', 'ArtGen');   // /artgen/… 读仓库的 ArtGen（迷雾样张用同一张云贴图）
const PORT = Number(process.env.PORT || process.env.XW_THREE_PORT || 5196);
const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.mjs': 'text/javascript', '.json': 'application/json', '.png': 'image/png', '.glb': 'model/gltf-binary' };

http.createServer((req, res) => {
	const rel = decodeURIComponent(new URL(req.url, 'http://x').pathname).replace(/^\/+/, '') || 'preview.html';
	const base = rel.startsWith('artgen/') ? ARTGEN : ROOT;
	const file = path.resolve(base, base === ARTGEN ? rel.slice('artgen/'.length) : rel);
	if (!file.startsWith(base + path.sep) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
		res.writeHead(404); res.end('not found'); return;
	}
	res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store' });
	fs.createReadStream(file).pipe(res);
}).listen(PORT, '127.0.0.1', () => console.log(`XW model preview: http://127.0.0.1:${PORT}/preview.html`));
