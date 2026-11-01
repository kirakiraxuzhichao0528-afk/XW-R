// 画风重做 G-0 样张的公用件（DevDocs/5-Flow/Plans/画风重做.md）：调色板、几何小工具、按材质键合并的批、
// 三阶色材质（季节积雪、草摆、季节色由全局参数驱动）、墨线后处理、光晕。只给样张页用，还没接 lib.mjs / build_models.mjs。
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
export { THREE, mergeGeometries };

THREE.ColorManagement.enabled = false;   // 颜色按显示值写

// ---------- 调色板（显示值） ----------
export const C = {
	ink: 0x1b1218, ink2: 0x2a1a1e,
	red_glow: 0xff3b30, ember: 0xff8a2a, flame_in: 0xffd34a, occult: 0x9e1c2a,
	cream: 0xefe2c4, cream_sh: 0xcdb994, bone: 0xe6dcc0,
	// 2026-11-01 往咩咩靠：木头偏红褐到紫黑、石头偏紫灰、瓦顶深红、石板顶紫黑（用户：色彩不够咩咩、缺红）
	wood: 0x5c2f30, wood_dk: 0x2e1a24, wood_lt: 0x8a4b3c, thatch: 0x8e7040, thatch_dk: 0x5e4626,
	stone: 0x9d95a3, stone2: 0x81798d, stone3: 0xb6adbb, stone_dk: 0x564c66, marble: 0xece2d0, terracotta: 0xa8282c,
	moss: 0x4f8a3a, moss_lt: 0x7fb050, moss_dk: 0x2f5a2e,
	dirt: 0x6d4538, dirt_lt: 0x8a5b48, soil: 0x5a3c33,
	berry: 0xd7263d, petal_red: 0xd2232f, petal_white: 0xf2ece0, petal_yellow: 0xf0c43c, petal_blue: 0x6f8fe0, petal_c: 0x2a1418,
	pine: 0x2c5a4c, pine_lt: 0x3f7563, bark: 0x5a3e34, bark_lt: 0x8a6a58, birch: 0xe6e0d6,
	sand_rock: 0xc0683a, sand_rock_dk: 0x8e4228, tamarisk: 0xe48aa8,
	rain_leaf: 0x2f8a6e, palm: 0x4f9a52, mush_cyan: 0x52e0d0, mush_cap: 0xc8546a, mush_stem: 0xe8dcc4,
	reed: 0x8aa058, cattail: 0x6a4228, lily: 0x4f9a52, char: 0x2a2224, ash: 0x5a5458, crystal: 0xff4a2a,
	corrupt: 0x7a4ab0, corrupt_lt: 0xb08ae0, eye_white: 0xf2eaf0, eye_iris: 0xb03ad0,
	coral_pink: 0xe8708a, coral_org: 0xf0964a, seaweed: 0x3a8a5a, ice: 0xd8ecf6,
	tree_glow: 0xcfefff, tree_bark: 0x9fb8d8,
	gold: 0xe2b23c, gold_dk: 0xa87a22, slate: 0x4a3a62, slate_lt: 0x64528a, plaster: 0xeee0c4, plaster_sh: 0xcfb894, mortar: 0x4a4440, bronze: 0x3f9a86, win: 0xffc070,
};

// ---------- 工具 ----------
export function rng(seed) { let s = seed >>> 0 || 1; return () => { s = (s + 0x6D2B79F5) >>> 0; let t = s; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
export function h3(x, y, z, s) { const h = Math.sin(x * 127.1 + y * 311.7 + z * 74.7 + s * 19.19) * 43758.5453; return h - Math.floor(h); }
// 顶点抖动：只给有机物（石、苔、树冠）用；建筑照常规整
export function jitter(g, a, s = 1) {
	const p = g.attributes.position;
	for (let i = 0; i < p.count; i++) {
		const x = p.getX(i), y = p.getY(i), z = p.getZ(i), kx = Math.round(x * 400), ky = Math.round(y * 400), kz = Math.round(z * 400);
		p.setXYZ(i, x + (h3(kx, ky, kz, s) - .5) * a, y + (h3(ky, kz, kx, s + 3) - .5) * a, z + (h3(kz, kx, ky, s + 7) - .5) * a);
	}
	g.computeVertexNormals(); return g;
}
export const v2 = (x, y) => new THREE.Vector2(x, y);
export function T(x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, sx = 1, sy = sx, sz = sx) {
	return new THREE.Matrix4().compose(new THREE.Vector3(x, y, z), new THREE.Quaternion().setFromEuler(new THREE.Euler(rx, ry, rz, 'YXZ')), new THREE.Vector3(sx, sy, sz));
}
// 值噪声 + fbm（地形、地表用）
export function vnoise(x, z, s = 0) {
	const i = Math.floor(x), j = Math.floor(z), fx = x - i, fz = z - j, u = fx * fx * (3 - 2 * fx), v = fz * fz * (3 - 2 * fz);
	const a = h3(i, j, 0, s), b = h3(i + 1, j, 0, s), c = h3(i, j + 1, 0, s), d = h3(i + 1, j + 1, 0, s);
	return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
export const fbm = (x, z, s = 0) => (vnoise(x, z, s) * 0.55 + vnoise(x * 2.1, z * 2.1, s + 1) * 0.3 + vnoise(x * 4.3, z * 4.3, s + 2) * 0.15);

// ---------- 全局着色参数（季节积雪、草摆、时间） ----------
export const SH = {
	uTime: { value: 0 }, uSnow: { value: 0 }, uSnowMask: { value: null }, uSnowCol: { value: new THREE.Color(0xeef0fa) },
	uMapMin: { value: new THREE.Vector2(0, 0) }, uMapSize: { value: new THREE.Vector2(1, 1) },
	uMap2: { value: null }, uSeasonMix: { value: 0 },
	uDetail: { value: new THREE.Vector2(16, 30) },   // 细节件（草、花、小石）从多远开始淡、多远全隐
};
// 细节件的抖动淡出：按到镜头的距离丢像素（同 UE 的 DitherTemporalAA 遮罩），颜色那遍与法线那遍用同一个丢法
const DETAIL_GLSL = `uniform vec2 uDetail;
bool xwDetailCut(vec3 wp) { float f = smoothstep(uDetail.x, uDetail.y, distance(wp, cameraPosition)); vec2 q = floor(gl_FragCoord.xy); float h = fract(sin(dot(q, vec2(12.9898, 78.233))) * 43758.5453); return h < f; }`;

// 季节色：fol 键 → [春, 夏, 秋, 冬]；null = 这一季藏起来（落叶树冬天、花冬天）
export const FOL = {
	decid: [0x9fd060, 0x4f8a3a, 0xe0862b, null], decid2: [0xb8d870, 0x6a9e42, 0xc8452f, null], decid3: [0xf0b8c8, 0x5a9440, 0xe8b030, null],
	pine: [0x34685a, 0x2c5a4c, 0x2c5a4c, 0x2c5a4c], shrub: [0x5f9e48, 0x3d6b35, 0x8a6a2e, 0x5a5a48], tundra_shrub: [0x7a9a5a, 0x6a8a4a, 0xc8402e, 0x7a5a50],
	g_temperate: [0xa8d45e, 0x76b048, 0xd0a448, 0xa8b0a8], g_plains: [0xc8c868, 0xd0b44a, 0xe0a040, 0xc0b498], g_desert: [0xe8a858, 0xe88a3a, 0xd8702e, 0xd09060],
	g_tundra: [0x86c0a4, 0x6aa890, 0xb89060, 0xc8d0d8], g_rain: [0x48b08c, 0x34967a, 0x34967a, 0x2f8a70], g_marsh: [0x9ab060, 0x86a050, 0xb89a50, 0xa09478],
	g_volc: [0x7a8a40, 0x6a7a38, 0x8a6a30, 0x6a6a5a], g_corrupt: [0xb07ae8, 0x9a62d8, 0xc06ad0, 0x9a8ac8], wheat: [0x9ccc5a, 0xb8c050, 0xe8b440, null],
	flower: [1, 1, 1, null],   // 只控制显隐，颜色在键里
};
export const SEASON = { a: 1, b: 1, t: 1 };   // 从季节 a 过渡到 b，进度 t
const lerpCol = new THREE.Color(), cA = new THREE.Color(), cB = new THREE.Color();
export function folColor(cat) {
	const L = FOL[cat], a = L[SEASON.a], b = L[SEASON.b];
	if (a === null && b === null) return null;
	if (a === null) return SEASON.t > 0.5 ? cA.set(b) : null;
	if (b === null) return SEASON.t < 0.5 ? cA.set(a) : null;
	return lerpCol.copy(cA.set(a)).lerp(cB.set(b), SEASON.t);
}

// ---------- 材质 ----------
const gradient = (() => { const t = new THREE.DataTexture(new Uint8Array([86, 168, 255]), 3, 1, THREE.RedFormat); t.minFilter = t.magFilter = THREE.NearestFilter; t.needsUpdate = true; return t; })();
const matCache = new Map(), FOL_MATS = new Map(), WIN_MATS = [];
// 窗光：白天暗、夜里亮（窗是 emi + win 的面）
export function setWindowGlow(k) { for (const m of WIN_MATS) { m.emissiveIntensity = k; m.color.setRGB(0.12 + 0.5 * k, 0.1 + 0.36 * k, 0.1 + 0.2 * k); } }
// ud：col 颜色 · fol 季节色键 · emi 自发光 · ds 双面 · vc 顶点色 · sway 草摆 · snow 积雪（默认开）· map 贴图 · season2 地表季节交叉淡入
export function matFor(ud, shade) {
	const key = [shade, ud.fol ? 'fol:' + ud.fol + (ud.flowerCol || '') : ud.col, ud.emi, ud.ds, ud.vc, ud.sway, ud.snow !== false, ud.map ? ud.map.uuid : '', ud.season2, ud.win, ud.detail].join('|');
	if (matCache.has(key)) return matCache.get(key);
	const o = { color: ud.fol ? (ud.flowerCol ?? 0xffffff) : ud.col, vertexColors: !!ud.vc, side: ud.ds ? THREE.DoubleSide : THREE.FrontSide, map: ud.map || null };
	if (ud.emi) Object.assign(o, { emissive: ud.col, emissiveIntensity: 1 });
	const m = shade === 'toon' ? new THREE.MeshToonMaterial({ ...o, gradientMap: gradient }) : new THREE.MeshLambertMaterial({ ...o, flatShading: true });
	const snow = ud.snow !== false && !ud.emi, sway = !!ud.sway, s2 = !!ud.season2, det = !!ud.detail;
	m.onBeforeCompile = s => {
		Object.assign(s.uniforms, SH);
		s.vertexShader = s.vertexShader
			.replace('#include <common>', `#include <common>\nuniform float uTime; varying vec3 vWPos; varying vec3 vWNrm;${sway ? '\nattribute float sway;' : ''}`)
			.replace('#include <begin_vertex>', `#include <begin_vertex>${sway ? `
			{ float ph = transformed.x * 1.7 + transformed.z * 2.3; transformed.x += sin(uTime * 1.7 + ph) * 0.022 * sway; transformed.z += cos(uTime * 1.3 + ph) * 0.016 * sway; }` : ''}`)
			.replace('#include <worldpos_vertex>', `#include <worldpos_vertex>
			vWPos = (modelMatrix * vec4(transformed, 1.0)).xyz; vWNrm = normalize(mat3(modelMatrix) * objectNormal);`);
		s.fragmentShader = s.fragmentShader
			.replace('#include <common>', `#include <common>
			uniform float uSnow, uSeasonMix; uniform sampler2D uSnowMask, uMap2; uniform vec2 uMapMin, uMapSize; uniform vec3 uSnowCol; varying vec3 vWPos; varying vec3 vWNrm;
			${det ? DETAIL_GLSL : ''}`)
			.replace('#include <clipping_planes_fragment>', det ? '#include <clipping_planes_fragment>\n			if (xwDetailCut(vWPos)) discard;' : '#include <clipping_planes_fragment>')
			.replace('#include <map_fragment>', s2 ? `#ifdef USE_MAP
			diffuseColor *= mix(texture2D(map, vMapUv), texture2D(uMap2, vMapUv), uSeasonMix);
			#endif` : '#include <map_fragment>')
			.replace('#include <color_fragment>', `#include <color_fragment>${snow ? `
			{ vec2 suv = (vWPos.xz - uMapMin) / uMapSize; float sm = texture2D(uSnowMask, suv).r; float up = smoothstep(0.35, 0.75, normalize(vWNrm).y);
			  diffuseColor.rgb = mix(diffuseColor.rgb, uSnowCol, clamp(uSnow * sm * up * 1.15, 0.0, 1.0)); }` : ''}`);
	};
	m.customProgramCacheKey = () => `xw${snow ? 1 : 0}${sway ? 1 : 0}${s2 ? 1 : 0}${det ? 1 : 0}`;
	m.userData.fol = ud.fol || null; m.userData.flower = ud.flowerCol != null;
	if (ud.win) WIN_MATS.push(m);
	matCache.set(key, m);
	if (ud.fol) { if (!FOL_MATS.has(ud.fol)) FOL_MATS.set(ud.fol, []); FOL_MATS.get(ud.fol).push(m); }
	return m;
}
// 季节色更新：每帧（过渡时）改材质颜色；返回这一季该藏起来的键
export function updateFoliage() {
	const hidden = new Set();
	for (const [cat, mats] of FOL_MATS) {
		const c = folColor(cat);
		if (c === null) { hidden.add(cat); continue; }
		for (const m of mats) if (!m.userData.flower) m.color.copy(c);
	}
	return hidden;
}
export function mesh(geo, ud, o = {}) {
	const m = new THREE.Mesh(geo);
	m.userData = { ...ud, vc: !!geo.attributes.color };
	m.castShadow = o.cast !== false; m.receiveShadow = true;
	return m;
}
// 同材质键的小件合成一个网格；ud 写成对象，键由它生成
export class Batch {
	constructor() { this.m = new Map(); }
	add(ud, g, mtx) {
		if (typeof ud === 'number') ud = { col: ud };
		g = g.index ? g.toNonIndexed() : g.clone();
		if (g.attributes.uv) g.deleteAttribute('uv');
		if (mtx) g.applyMatrix4(mtx);
		if (ud.sway && !g.attributes.sway) g.setAttribute('sway', new THREE.Float32BufferAttribute(new Float32Array(g.attributes.position.count), 1));
		const key = JSON.stringify(ud);
		if (!this.m.has(key)) this.m.set(key, { ud, list: [] });
		this.m.get(key).list.push(g); return this;
	}
	into(group, o = {}) {
		for (const { ud, list } of this.m.values()) {
			const g = mergeGeometries(list); if (!g) continue;
			const m = mesh(g, ud, { cast: o.cast !== false && !ud.emi }); group.add(m);
		}
		return group;
	}
}

// ---------- 光晕与灯 ----------
const haloTex = (() => {
	if (typeof document === 'undefined') return null;   // Node 里导出（build_style_models.mjs）不画光晕
	const c = document.createElement('canvas'); c.width = c.height = 64; const x = c.getContext('2d');
	const g = x.createRadialGradient(32, 32, 0, 32, 32, 32); g.addColorStop(0, 'rgba(255,255,255,1)'); g.addColorStop(0.25, 'rgba(255,255,255,.5)'); g.addColorStop(1, 'rgba(255,255,255,0)');
	x.fillStyle = g; x.fillRect(0, 0, 64, 64); return new THREE.CanvasTexture(c);
})();
export const HALOS = [], LIGHTS = [], FLAMES = [];
export function halo(col, size, kind = 'lamp') {
	const s = new THREE.Sprite(new THREE.SpriteMaterial({ map: haloTex, color: col, transparent: true, blending: THREE.AdditiveBlending, depthWrite: false, fog: false }));
	s.scale.setScalar(size); s.layers.set(1); s.userData.kind = kind; HALOS.push(s); return s;
}
// 挂件（进 UE 时单独导出、按建了哪栋楼摆上去）：挂件的零件放进这个子组，样张里照常显示；导出按 userData.piece 分开
export function piece(g, name) { const s = new THREE.Group(); s.userData.piece = name; g.add(s); return s; }
export function plight(col, intensity, dist) { const l = new THREE.PointLight(col, intensity, dist, 1.4); l.userData.base = intensity; LIGHTS.push(l); return l; }

// ---------- 墨线后处理 ----------
export function makeOutline(renderer, camera) {
	const rtColor = new THREE.WebGLRenderTarget(1, 1, { depthTexture: new THREE.DepthTexture(1, 1), type: THREE.HalfFloatType });
	const rtNormal = new THREE.WebGLRenderTarget(1, 1);
	const normalMat = new THREE.MeshNormalMaterial({ side: THREE.DoubleSide });
	const normalDetail = new THREE.MeshNormalMaterial({ side: THREE.DoubleSide });
	normalDetail.onBeforeCompile = s => {
		s.uniforms.uDetail = SH.uDetail;
		// 法线材质的片元着色器没有 <common>，声明一律插在 main 前
		s.vertexShader = s.vertexShader.replace('void main() {', 'varying vec3 vWPos;\nvoid main() {').replace('#include <project_vertex>', '#include <project_vertex>\nvWPos = (modelMatrix * vec4(transformed, 1.0)).xyz;');
		s.fragmentShader = s.fragmentShader.replace('void main() {', 'varying vec3 vWPos;\n' + DETAIL_GLSL + '\nvoid main() {').replace('#include <clipping_planes_fragment>', '#include <clipping_planes_fragment>\nif (xwDetailCut(vWPos)) discard;');
	};
	normalDetail.customProgramCacheKey = () => 'xwdet';
	const swapped = [];
	const NORMAL_BG = new THREE.Color(0x8080ff);
	const post = new THREE.ShaderMaterial({
		uniforms: {
			tColor: { value: rtColor.texture }, tNormal: { value: rtNormal.texture }, tDepth: { value: rtColor.depthTexture }, texel: { value: new THREE.Vector2() }, lw: { value: 1.4 }, near: { value: camera.near }, far: { value: camera.far }, inkOn: { value: 1 }, ink: { value: new THREE.Color(C.ink) }, vig: { value: 0.45 }, fadeNear: { value: 48 }, fadeFar: { value: 130 }, grain: { value: 0.035 }, time: { value: 0 },
			// 「丁」蓝灰云（现在游戏里迷雾后处理的近似）：按深度反算世界坐标，视线与云层平面的交点在没见过的地方就盖云
			fogOn: { value: 0 }, fogMask: { value: null }, fogMin: { value: new THREE.Vector2() }, fogSize: { value: new THREE.Vector2(1, 1) }, fogY: { value: 3 }, fogCol: { value: new THREE.Color(0x7d8aa0) }, fogDay: { value: 1 },
			projInv: { value: camera.projectionMatrixInverse }, viewInv: { value: camera.matrixWorld }, camPos: { value: camera.position },
		},
		vertexShader: 'varying vec2 vUv; void main(){ vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }',
		fragmentShader: `
			uniform sampler2D tColor, tNormal, tDepth, fogMask; uniform vec2 texel, fogMin, fogSize; uniform float lw, near, far, inkOn, vig, fadeNear, fadeFar, grain, time, fogOn, fogY, fogDay; uniform vec3 ink, fogCol, camPos; uniform mat4 projInv, viewInv; varying vec2 vUv;
			float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
			float n2(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }
			float invz(vec2 uv) { float d = texture2D(tDepth, uv).x * 2.0 - 1.0; return (far + near - d * (far - near)) / (2.0 * near * far); }
			vec3 nrm(vec2 uv) { return texture2D(tNormal, uv).xyz * 2.0 - 1.0; }
			float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
			void main() {
				float c0 = invz(vUv), dist = 1.0 / c0;
				float w = lw * mix(1.0, 0.6, smoothstep(15.0, 60.0, dist));   // 远处线变细
				vec2 o = texel * w;
				float l = invz(vUv - vec2(o.x, 0.0)), r = invz(vUv + vec2(o.x, 0.0)), u = invz(vUv + vec2(0.0, o.y)), d = invz(vUv - vec2(0.0, o.y));
				float lap = (abs(l + r - 2.0 * c0) + abs(u + d - 2.0 * c0)) / max(c0, 1e-6);
				float de = smoothstep(0.015, 0.05, lap);
				vec3 n0 = nrm(vUv);
				float ne = max(max(1.0 - dot(n0, nrm(vUv - vec2(o.x, 0.0))), 1.0 - dot(n0, nrm(vUv + vec2(o.x, 0.0)))), max(1.0 - dot(n0, nrm(vUv + vec2(0.0, o.y))), 1.0 - dot(n0, nrm(vUv - vec2(0.0, o.y)))));
				ne = smoothstep(0.35, 0.6, ne);
				float e = max(de, ne) * inkOn * (1.0 - smoothstep(fadeNear, fadeFar, dist));
				vec3 col = texture2D(tColor, vUv).rgb;
				col = mix(col, ink, e * 0.92);
				if (fogOn > 0.5) {
					vec4 vp = projInv * vec4(vUv * 2.0 - 1.0, texture2D(tDepth, vUv).x * 2.0 - 1.0, 1.0); vp /= vp.w;
					vec3 wp = (viewInv * vp).xyz, rd = normalize(wp - camPos);
					float tp = (fogY - camPos.y) / rd.y;
					if (rd.y < 0.0 && tp > 0.0) {
						vec3 hit = camPos + rd * min(tp, length(wp - camPos));
						vec2 fuv = (hit.xz - fogMin) / fogSize;
						float m = (fuv.x < 0.0 || fuv.y < 0.0 || fuv.x > 1.0 || fuv.y > 1.0) ? 1.0 : texture2D(fogMask, fuv).r;
						float cn = n2(hit.xz * 0.25 + time * 0.03) * 0.6 + n2(hit.xz * 0.7 - time * 0.05) * 0.4;
						col = mix(col, fogCol * (0.85 + cn * 0.3) * mix(0.35, 1.0, fogDay), smoothstep(0.25, 0.7, m));
					}
				}
				float vd = length((vUv - 0.5) * vec2(1.25, 1.0));
				col *= 1.0 - vig * smoothstep(0.32, 0.8, vd);
				col += (hash(vUv * 913.0 + time) - 0.5) * grain;
				gl_FragColor = vec4(col, 1.0);
			}`,
		depthTest: false, depthWrite: false,
	});
	const postScene = new THREE.Scene(), postCam = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
	postScene.add(new THREE.Mesh(new THREE.PlaneGeometry(2, 2), post));
	return {
		post,
		setSize(w, h) { rtColor.setSize(w, h); rtNormal.setSize(w, h); post.uniforms.texel.value.set(1 / w, 1 / h); },
		render(scene) {
			renderer.setRenderTarget(rtColor); renderer.render(scene, camera);
			const fog = scene.fog, bg = scene.background; scene.fog = null; scene.background = NORMAL_BG;
			scene.traverse(o => { if (o.isMesh) { swapped.push(o, o.material); o.material = o.userData.detail ? normalDetail : normalMat; } });
			camera.layers.set(0); renderer.setRenderTarget(rtNormal); renderer.render(scene, camera); camera.layers.enable(1);
			for (let i = 0; i < swapped.length; i += 2) swapped[i].material = swapped[i + 1];
			swapped.length = 0; scene.fog = fog; scene.background = bg;
			renderer.setRenderTarget(null); renderer.render(postScene, postCam);
		},
	};
}
