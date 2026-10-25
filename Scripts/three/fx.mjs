// 效果层（2026-10-25 地图美术重做 R-1）：模型自带的效果描述（model.fx）与建模时埋的发射点（烟囱、钟、火盆……）在这里变成
// three.js 的灯、粒子、雾、特殊着色面；点一格时按类别做合乎现实的反应。UE 那边照同一份描述实现（DevDocs/5-Flow/Plans/_Done/地图美术重做.md R-8）。
//
// 效果描述（模型局部坐标，厘米，Y 朝上）：
// | type | 字段 | 是什么 |
// | light | pos, color, intensity, radius, pulse | 点光；pulse = 呼吸频率（0 不呼吸） |
// | particles | kind, pos, count, radius, height, color, color2, size, speed | 常驻粒子：spores 螺旋上升的孢子 · fireflies 萤火 · embers 火星 · ash 灰烬 · snow 雪 · bubbles 气泡 · leaves 落叶 · motes 浮尘 · smoke 烟 · steam 蒸汽 · drips 往下滴 |
// | mist | pos, inner, outer, color, opacity | 贴地的一圈雾 |
// | surface | shader, pos, radius, rx, params | 特殊着色的平面：eye 眼（眠眼湖）· lava 岩浆池 · water 水池 · ichor 原生质池 · vortex 漩涡 · veil 半透明水面 · runes 发光符文圈 |
// | whisper | text, height | 点击时浮在头顶的低语 |
import * as THREE from 'three';

export const COMMON_GLSL = `
	float h21(vec2 p){ return fract(sin(dot(p, vec2(127.1,311.7))) * 43758.5453); }
	float vn(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);
		return mix(mix(h21(i), h21(i+vec2(1.0,0.0)), f.x), mix(h21(i+vec2(0.0,1.0)), h21(i+vec2(1.0,1.0)), f.x), f.y); }
	float fbm(vec2 p){ float s = 0.0, a = 0.5; for(int i=0;i<5;i++){ s += a*vn(p); p = p*2.03 + 17.1; a *= 0.5; } return s; }
	vec3 lin(vec3 c){ return pow(c, vec3(2.2)); }
`;

const col = (c) => new THREE.Color(c);

// ---------------------------------------------------------------- 粒子（一个 Points，顶点着色器里算轨迹；kind 决定运动）
const PARTICLE_KINDS = { spores: 0, fireflies: 1, embers: 2, ash: 3, snow: 4, bubbles: 5, leaves: 6, motes: 7, smoke: 8, steam: 9, drips: 10 };
function particles(d, shared) {
	const n = d.count ?? 60;
	const g = new THREE.BufferGeometry();
	const seed = new Float32Array(n * 3);
	for (let i = 0; i < n * 3; i++) { seed[i] = Math.random(); }
	g.setAttribute('position', new THREE.Float32BufferAttribute(new Float32Array(n * 3), 3));
	g.setAttribute('aSeed', new THREE.Float32BufferAttribute(seed, 3));
	const u = {
		uTime: shared.uTime, uBurst: { value: -100 }, uKind: { value: PARTICLE_KINDS[d.kind] ?? 0 },
		uOrigin: { value: new THREE.Vector3(...(d.pos ?? [0, 0, 0])) }, uRadius: { value: d.radius ?? 40 }, uHeight: { value: d.height ?? 120 },
		uColor: { value: col(d.color ?? '#7ff5d8') }, uColor2: { value: col(d.color2 ?? d.color ?? '#a070ff') }, uSize: { value: d.size ?? 4 }, uSpeed: { value: d.speed ?? 1 },
		uBurstOnly: { value: d.burstOnly ? 1 : 0 },
	};
	const additive = !['ash', 'snow', 'leaves', 'smoke', 'steam', 'drips'].includes(d.kind);
	const m = new THREE.ShaderMaterial({
		uniforms: u, transparent: true, depthWrite: false, blending: additive ? THREE.AdditiveBlending : THREE.NormalBlending,
		vertexShader: `uniform float uTime, uBurst, uKind, uRadius, uHeight, uSize, uSpeed, uBurstOnly; uniform vec3 uOrigin; attribute vec3 aSeed; varying float vA; varying float vT; varying float vK;
			void main(){
				float k = uKind; vK = k;
				float burst = clamp(1.0 - (uTime - uBurst) / 2.5, 0.0, 1.0);
				float sp = uSpeed * (1.0 + burst * 2.5);
				vec3 p; float a = 1.0;
				float t = fract(aSeed.x + uTime * sp * (0.05 + aSeed.y * 0.06));
				if (k < 0.5) { // spores：螺旋上升，越高越散
					float ang = aSeed.z * 6.2832 + t * 7.0; float rad = 3.0 + t * uRadius * (0.4 + aSeed.y);
					p = vec3(cos(ang) * rad, t * uHeight, sin(ang) * rad); a = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.6, 1.0, t));
				} else if (k < 1.5) { // fireflies：在一圈里慢慢绕、上下浮
					float ang = aSeed.x * 6.2832 + uTime * 0.08 * (aSeed.y - 0.5) * sp; float rad = uRadius * (0.6 + aSeed.y * 0.4);
					p = vec3(cos(ang) * rad, uHeight * (0.2 + aSeed.z * 0.6) + sin(uTime * 1.3 + aSeed.x * 20.0) * 8.0, sin(ang) * rad); a = 0.5 + 0.5 * sin(uTime * 2.0 + aSeed.z * 30.0);
				} else if (k < 2.5 || k > 8.5 && k < 9.5) { // embers 火星 / steam 蒸汽：往上飘、左右晃
					float r0 = uRadius * sqrt(aSeed.y);
					p = vec3(cos(aSeed.z * 6.28) * r0 + sin(t * 6.0 + aSeed.x * 9.0) * 6.0 * t, t * uHeight, sin(aSeed.z * 6.28) * r0 + cos(t * 5.0 + aSeed.y * 9.0) * 6.0 * t);
					a = (1.0 - t) * smoothstep(0.0, 0.1, t);
				} else if (k < 4.5 || k > 5.5 && k < 6.5 || k > 9.5) { // ash 灰 / snow 雪 / leaves 落叶 / drips 滴：从上往下落
					float r0 = uRadius * sqrt(aSeed.y); float fall = k > 9.5 ? 1.6 : 1.0;
					p = vec3(cos(aSeed.z * 6.28) * r0 + sin(t * 9.0 + aSeed.x * 7.0) * (k > 5.5 && k < 6.5 ? 10.0 : 4.0), uHeight * (1.0 - fract(t * fall)), sin(aSeed.z * 6.28) * r0 + cos(t * 7.0) * 4.0);
					a = smoothstep(0.0, 0.1, t) * (1.0 - smoothstep(0.85, 1.0, t));
				} else if (k < 5.5) { // bubbles：从水底冒上来
					float r0 = uRadius * sqrt(aSeed.y);
					p = vec3(cos(aSeed.z * 6.28) * r0, t * uHeight, sin(aSeed.z * 6.28) * r0 + sin(t * 10.0) * 1.5); a = 1.0 - t;
				} else if (k < 7.5) { // motes：浮尘，慢慢漂
					p = vec3((aSeed.x - 0.5) * 2.0 * uRadius + sin(uTime * 0.3 + aSeed.y * 9.0) * 6.0, aSeed.y * uHeight + sin(uTime * 0.5 + aSeed.z * 9.0) * 4.0, (aSeed.z - 0.5) * 2.0 * uRadius);
					a = 0.4 + 0.4 * sin(uTime + aSeed.x * 30.0);
				} else { // smoke：一缕往上、越高越大越淡
					p = vec3(sin(t * 3.0 + aSeed.x * 6.0) * 3.0 * t + t * 10.0, t * uHeight, cos(t * 2.0 + aSeed.y * 6.0) * 3.0 * t);
					a = (1.0 - t) * smoothstep(0.0, 0.15, t) * 0.6;
				}
				if (uBurstOnly > 0.5) a *= burst;
				else a *= 1.0 + burst * 1.5;
				vA = a; vT = t;
				vec4 mv = modelViewMatrix * vec4(uOrigin + p, 1.0);
				float s = uSize * (0.6 + aSeed.y * 0.8) * (k > 7.5 && k < 9.5 ? (1.0 + t * 3.0) : 1.0) * (1.0 + burst * 0.6);
				gl_PointSize = s * (320.0 / -mv.z);
				gl_Position = projectionMatrix * mv;
			}`,
		fragmentShader: `uniform vec3 uColor, uColor2; varying float vA; varying float vT; varying float vK;
			void main(){ vec2 c = gl_PointCoord - 0.5; float d = length(c);
				float shape = 1.0 - smoothstep(0.15, 0.5, d);
				if (vK > 5.5 && vK < 6.5) shape = 1.0 - smoothstep(0.2, 0.5, length(c * vec2(1.0, 2.2)));
				vec3 cc = mix(uColor, uColor2, vT);
				gl_FragColor = vec4(cc * (vK < 2.5 ? 1.6 : 1.0), shape * vA);
				if (gl_FragColor.a < 0.01) discard; }`,
	});
	const pts = new THREE.Points(g, m);
	pts.frustumCulled = false;
	return { obj: pts, burst: (t) => { u.uBurst.value = t; }, kind: d.kind };
}

// ---------------------------------------------------------------- 贴地的雾
function mist(d, shared) {
	const g = new THREE.RingGeometry(d.inner ?? 20, d.outer ?? 110, 96, 1);
	const m = new THREE.ShaderMaterial({
		uniforms: { uTime: shared.uTime, uColor: { value: col(d.color ?? '#c0f2ea') }, uOp: { value: d.opacity ?? 0.35 }, uIn: { value: d.inner ?? 20 }, uOut: { value: d.outer ?? 110 } },
		transparent: true, depthWrite: false,
		vertexShader: 'varying vec2 vP; void main(){ vP = position.xy; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }',
		fragmentShader: COMMON_GLSL + `uniform float uTime, uOp, uIn, uOut; uniform vec3 uColor; varying vec2 vP;
			void main(){ float r = length(vP), a = atan(vP.y, vP.x);
				float n = fbm(vec2(a * 3.0 + uTime * 0.06, r * 0.03 - uTime * 0.05));
				float band = smoothstep(uIn, uIn + (uOut - uIn) * 0.4, r) * (1.0 - smoothstep(uOut - (uOut - uIn) * 0.3, uOut, r));
				gl_FragColor = vec4(uColor, band * smoothstep(0.45, 0.8, n) * uOp); }`,
	});
	const mesh = new THREE.Mesh(g, m);
	mesh.rotation.x = -Math.PI / 2;
	mesh.position.set(...(d.pos ?? [0, 4, 0]));
	return { obj: mesh };
}

// ---------------------------------------------------------------- 特殊着色面
const SURFACES = {
	// 眠眼湖：浅滩光斑、角膜缘、放射的虹膜纤维、瞳孔里有星的深渊；跟着看的方向偏（uLook），靠近放大（uDil），唤醒时收缩并推出一圈光（uPulse）
	eye: `uniform float uTime, uDil, uPulse, uR; uniform vec2 uLook; varying vec2 vP;
		void main(){
			vec2 p = vP / uR; float r = length(p);
			vec2 c = p - uLook * 0.09; float rc = length(c), ang = atan(c.y, c.x);
			float pupilR = 0.17 * (1.0 + uDil * 0.55 - uPulse * 0.45) + 0.012 * sin(uTime * 1.3);
			vec3 shal = lin(vec3(0.16,0.62,0.58)), sand = lin(vec3(0.93,0.86,0.76));
			float caust = pow(abs(sin(fbm(p * 6.0 + vec2(uTime * 0.15, uTime * 0.1)) * 9.0)), 6.0);
			vec3 col = mix(shal, lin(vec3(0.08,0.36,0.46)), smoothstep(0.98, 0.62, r));
			col += caust * 0.1 * smoothstep(0.62, 0.95, r);
			col = mix(col, sand, smoothstep(0.93, 1.0, r));
			float foam = 1.0 - smoothstep(0.0, 0.025, abs(r - 0.94 - 0.012 * sin(ang * 7.0 + uTime * 1.5)));
			col = mix(col, vec3(1.0), foam * 0.8);
			float limb = smoothstep(0.58, 0.62, rc);
			float fib = fbm(vec2(ang * 7.0 + uTime * 0.05, rc * 9.0 - uTime * 0.08));
			float streak = pow(abs(sin(ang * 46.0 + fbm(vec2(ang * 3.0, rc * 4.0)) * 6.0)), 3.0);
			vec3 irisA = lin(vec3(0.05,0.30,0.78)), irisB = lin(vec3(0.30,0.85,1.0)), irisC = lin(vec3(0.72,0.98,1.0));
			vec3 iris = mix(irisA, irisB, smoothstep(0.25, 0.75, fib));
			iris = mix(iris, irisC, streak * 0.35 * smoothstep(pupilR, 0.5, rc));
			iris = mix(iris, irisC, (1.0 - smoothstep(0.0, 0.04, abs(rc - pupilR - 0.07))) * 0.35);
			iris *= 0.55 + 0.35 * (1.0 - rc / 0.6);
			iris = mix(iris, lin(vec3(0.02,0.08,0.22)), smoothstep(0.5, 0.6, rc));
			iris *= 1.0 + uPulse * 1.2;
			col = mix(iris, col, limb);
			float pm = 1.0 - smoothstep(pupilR - 0.012, pupilR + 0.012, rc);
			vec2 sp = vec2(ang * 3.0 + uTime * 0.04, rc * 40.0);
			float star = step(0.985, h21(floor(sp * vec2(6.0, 1.0)))) * smoothstep(pupilR, 0.0, rc);
			vec3 abyss = lin(vec3(0.03,0.01,0.05)) + lin(vec3(0.45,0.30,0.85)) * star * (0.6 + 0.4 * sin(uTime * 3.0 + h21(floor(sp)) * 6.0));
			abyss += lin(vec3(0.25,0.10,0.40)) * smoothstep(pupilR, 0.0, rc) * 0.15;
			col = mix(col, abyss, pm);
			float wave = uPulse > 0.0 ? (1.0 - smoothstep(0.0, 0.03, abs(r - (1.0 - uPulse)))) * uPulse : 0.0;
			col += lin(vec3(0.6,1.0,0.95)) * wave * 1.5;
			float spec = 1.0 - smoothstep(0.0, 0.05, length((p - vec2(-0.2, 0.22)) * vec2(1.0, 1.6)));
			col += vec3(1.0) * spec * 0.6;
			gl_FragColor = vec4(col, 1.0); }`,
	// 岩浆池：暗壳裂开、亮纹流动；uHot 颜色，uPulse 点击翻涌
	lava: `uniform float uTime, uPulse, uR; uniform vec3 uHot, uCool; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p);
			float n = fbm(p * 4.0 + vec2(uTime * 0.12, -uTime * 0.08)), m = fbm(p * 9.0 - vec2(uTime * 0.2, uTime * 0.05));
			float crack = smoothstep(0.42, 0.5, n) * (1.0 - smoothstep(0.5, 0.62, n));
			float hot = smoothstep(0.35, 0.75, m) * (1.0 - r * 0.6) + crack + uPulse * 0.8;
			vec3 c = mix(uCool, uHot, clamp(hot, 0.0, 1.0)) * (1.0 + uPulse * 1.5 + crack * 1.5);
			gl_FragColor = vec4(c * (1.0 + 0.4 * smoothstep(0.7, 1.0, 1.0 - r)), 1.0 - smoothstep(0.96, 1.0, r)); }`,
	// 水池：深浅渐变、焦散光斑、点击处的涟漪
	water: `uniform float uTime, uPulse, uR; uniform vec3 uDeep, uShallow; uniform vec2 uHit; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p);
			vec3 c = mix(uDeep, uShallow, smoothstep(0.3, 1.0, r));
			float caust = pow(abs(sin(fbm(p * 7.0 + uTime * 0.1) * 9.0)), 6.0); c += caust * 0.12;
			float d = length(vP - uHit) / uR, ring = (1.0 - smoothstep(0.0, 0.04, abs(d - (1.0 - uPulse) * 0.8))) * uPulse;
			c += ring * 0.6;
			gl_FragColor = vec4(c, 0.92 * (1.0 - smoothstep(0.97, 1.0, r))); }`,
	// 原生质池：灰紫的肉质、慢慢鼓动的泡、发光的脓点
	ichor: `uniform float uTime, uPulse, uR; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p);
			float n = fbm(p * 5.0 + vec2(sin(uTime * 0.3), cos(uTime * 0.25)) * 0.6);
			float cell = smoothstep(0.55, 0.62, fbm(p * 12.0 + uTime * 0.05));
			vec3 c = mix(lin(vec3(0.32,0.24,0.40)), lin(vec3(0.78,0.62,0.74)), n) - cell * 0.15;
			float pus = step(0.92, h21(floor(p * 18.0))) * (0.6 + 0.4 * sin(uTime * 2.0 + h21(floor(p * 18.0)) * 9.0));
			c += lin(vec3(0.75,0.5,1.0)) * pus * 1.5 * (1.0 + uPulse * 2.0);
			gl_FragColor = vec4(c, 1.0 - smoothstep(0.95, 1.0, r)); }`,
	// 漩涡：海面螺旋、白沫，越往中心越深越快
	vortex: `uniform float uTime, uPulse, uR; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p), a = atan(p.y, p.x);
			float s = fract((a + log(r + 0.05) * 2.6 + uTime * (0.6 + uPulse)) / 6.2832 * 3.0);
			vec3 c = mix(lin(vec3(0.06,0.18,0.30)), lin(vec3(0.18,0.38,0.52)), smoothstep(0.2, 1.0, r));
			c = mix(c, vec3(0.92), smoothstep(0.86, 0.94, s) * smoothstep(0.08, 0.3, r));
			c *= smoothstep(0.0, 0.25, r) * 0.9 + 0.1;
			gl_FragColor = vec4(c, 1.0 - smoothstep(0.96, 1.0, r)); }`,
	// 半透明水面（盖在触须、礁石上面）
	veil: `uniform float uTime, uR; uniform vec3 uShallow; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p);
			float caust = pow(abs(sin(fbm(p * 6.0 + uTime * 0.1) * 9.0)), 6.0);
			gl_FragColor = vec4(uShallow + caust * 0.15, 0.38 * smoothstep(0.5, 0.55, r) * (1.0 - smoothstep(0.97, 1.0, r))); }`,
	// 发光符文圈：一圈慢转的刻文
	runes: `uniform float uTime, uPulse, uR; uniform vec3 uHot; varying vec2 vP;
		void main(){ vec2 p = vP / uR; float r = length(p), a = atan(p.y, p.x) + uTime * 0.1;
			float band = smoothstep(0.8, 0.84, r) * (1.0 - smoothstep(0.96, 1.0, r));
			float glyph = step(0.5, h21(floor(vec2(a * 12.0, r * 10.0)))) * band;
			float ring = (1.0 - smoothstep(0.0, 0.01, abs(r - 0.78))) + (1.0 - smoothstep(0.0, 0.01, abs(r - 0.98)));
			float v = glyph * 0.9 + ring;
			gl_FragColor = vec4(uHot * (1.5 + uPulse * 2.0), v * (0.7 + 0.3 * sin(uTime * 2.0))); if (gl_FragColor.a < 0.02) discard; }`,
};
function surface(d, shared) {
	const R = d.radius ?? 50;
	const u = { uTime: shared.uTime, uPulse: { value: 0 }, uR: { value: R }, uDil: { value: 0 }, uLook: { value: new THREE.Vector2() }, uHit: { value: new THREE.Vector2(9999, 9999) },
		uHot: { value: col(d.hot ?? '#ff7a1e') }, uCool: { value: col(d.cool ?? '#1a0c10') }, uDeep: { value: col(d.deep ?? '#0d3b52') }, uShallow: { value: col(d.shallow ?? '#2fb7a4') } };
	const transparent = ['water', 'veil', 'runes', 'lava', 'ichor', 'vortex'].includes(d.shader);
	const m = new THREE.ShaderMaterial({
		uniforms: u, transparent, depthWrite: !transparent || d.shader === 'lava' || d.shader === 'ichor' || d.shader === 'vortex',
		blending: d.shader === 'runes' ? THREE.AdditiveBlending : THREE.NormalBlending,
		vertexShader: 'varying vec2 vP; void main(){ vP = position.xy; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }',
		fragmentShader: COMMON_GLSL + SURFACES[d.shader],
	});
	const mesh = new THREE.Mesh(new THREE.CircleGeometry(R, 96), m);
	mesh.rotation.x = -Math.PI / 2;
	mesh.position.set(...(d.pos ?? [0, 0.5, 0]));
	if (d.sx) { mesh.scale.x = d.sx; }
	return { obj: mesh, u, shader: d.shader };
}

/**
 * 把一个模型的效果描述与发射点做成一组 three.js 对象。
 * 返回 { group, update(dt), react(localPoint), whisper }；group 跟着模型摆放（加进模型的父节点）
 */
export function createFX(fx, emitters, shared, opts = {}) {
	const group = new THREE.Group();
	const items = [];
	for (const d of fx) {
		if (d.type === 'light') {
			const l = new THREE.PointLight(col(d.color ?? '#ffcc88'), d.intensity ?? 2, d.radius ?? 300, 1.6);
			l.position.set(...(d.pos ?? [0, 40, 0]));
			group.add(l);
			items.push({ kind: 'light', l, base: d.intensity ?? 2, pulse: d.pulse ?? 0, flash: 0 });
		} else if (d.type === 'particles') {
			const p = particles(d, shared); group.add(p.obj); items.push({ kind: 'particles', p });
		} else if (d.type === 'mist') {
			group.add(mist(d, shared).obj);
		} else if (d.type === 'surface') {
			const s = surface(d, shared); group.add(s.obj); items.push({ kind: 'surface', s, pulse: 0 });
		}
	}
	// 发射点：烟囱冒烟（常驻淡烟、点击时一股）、火盆火苗、钟（点击时一圈金光）、泉眼气泡……
	for (const e of emitters) {
		const base = { pos: e.pos };
		let d = null;
		if (e.kind === 'smoke') { d = { kind: 'smoke', count: 14, radius: 1.5, height: 60, color: '#9a8f9a', color2: '#5a5060', size: 9, speed: 0.6 }; }
		else if (e.kind === 'fire') { d = { kind: 'embers', count: 16, radius: 2, height: 30, color: '#ffb347', color2: '#ff3a2a', size: 3, speed: 1.2 }; }
		else if (e.kind === 'spark') { d = { kind: 'embers', count: 10, radius: 3, height: 20, color: '#ffe08a', color2: '#ff7a1e', size: 2.5, speed: 1.5 }; }
		else if (e.kind === 'steam') { d = { kind: 'steam', count: 18, radius: 4, height: 50, color: '#e8eef2', color2: '#9aa8b4', size: 10, speed: 0.5 }; }
		else if (e.kind === 'bubbles') { d = { kind: 'bubbles', count: 16, radius: 8, height: 14, color: '#bff3e7', size: 3, speed: 1 }; }
		else if (e.kind === 'spores') { d = { kind: 'spores', count: 40, radius: 30, height: 120, color: '#4dffd2', color2: '#a070ff', size: 4, speed: 1 }; }
		else if (e.kind === 'motes') { d = { kind: 'motes', count: 20, radius: 20, height: 30, color: '#ffd9a0', size: 2.5 }; }
		else if (e.kind === 'leaves') { d = { kind: 'leaves', count: 14, radius: 18, height: 40, color: '#c0263a', color2: '#7a1a2a', size: 4, speed: 0.7, burstOnly: true }; }
		else if (e.kind === 'bell') { d = { kind: 'fireflies', count: 24, radius: 10, height: 6, color: '#ffd76a', size: 3.5, speed: 3, burstOnly: true }; }
		if (d) { const p = particles({ ...d, ...base }, shared); group.add(p.obj); items.push({ kind: 'particles', p, emitter: e.kind }); }
	}
	let pulse = 0;
	return {
		group,
		whisper: opts.whisper ?? null,
		update(dt) {
			pulse = Math.max(0, pulse - dt * 0.55);
			for (const it of items) {
				if (it.kind === 'light') { it.flash = Math.max(0, it.flash - dt * 1.2); it.l.intensity = it.base * (1 + (it.pulse ? 0.2 * Math.sin(shared.uTime.value * it.pulse) : 0)) + it.base * it.flash * 3; }
				if (it.kind === 'surface') { it.s.u.uPulse.value = pulse; }
			}
		},
		// 点击：粒子一阵、灯亮一下、特殊着色面翻涌 / 涟漪
		react(local) {
			pulse = 1;
			for (const it of items) {
				if (it.kind === 'particles') { it.p.burst(shared.uTime.value); }
				if (it.kind === 'light') { it.flash = 1; }
				if (it.kind === 'surface' && local) { it.s.u.uHit.value.set(local.x - it.s.obj.position.x, -(local.z - it.s.obj.position.z)); }
			}
		},
		surfaces: items.filter((i) => i.kind === 'surface').map((i) => i.s),
	};
}

// ---------------------------------------------------------------- 模型材质：顶点色（A = 0 自发光、A = 0.5 文明色）+ 动画标记（lib.mjs 的 ANIM）
// 常驻：枝叶摆、布飘、窗光微闪、水流光、岩浆流纹、原生质鼓动、火苗抖、发光呼吸、触须扭。
// 点击（uClick 时刻、uHit 点击处，模型局部坐标）：不做整体形变（房子不弹）；按类别——枝叶一阵沙沙、布一阵风、窗从点击处一圈圈亮起来、
// 水起涟漪、岩浆翻涌、原生质抽一下、火苗窜高、发光的亮一下、触须缩一下。UE 的 M_XWPrimVC 照这一段写（import_prim_models.py）
export function makeModelMaterial(shared, { civ = new THREE.Color(0.75, 0.2, 0.25) } = {}) {
	const m = new THREE.MeshStandardMaterial({ vertexColors: true, flatShading: true, roughness: 0.92, metalness: 0 });
	const u = { uClick: { value: -100 }, uHit: { value: new THREE.Vector3() }, uCiv: { value: civ } };
	m.userData.u = u;
	m.onBeforeCompile = (s) => {
		s.uniforms.uTime = shared.uTime; s.uniforms.uClick = u.uClick; s.uniforms.uHit = u.uHit; s.uniforms.uCiv = u.uCiv;
		s.vertexShader = 'uniform float uTime, uClick; uniform vec3 uHit; attribute vec2 uv1; varying vec2 vAnim; varying vec3 vLocal;\n' + s.vertexShader.replace('#include <begin_vertex>', `#include <begin_vertex>
			vAnim = uv1; vLocal = position;
			float kind = uv1.y, flex = uv1.x, ph = dot(position.xz, vec2(0.013, 0.017)) * 6.0;
			float dt = uTime - uClick, gust = (dt > 0.0 && dt < 3.0) ? exp(-dt * 1.6) : 0.0;
			if (abs(kind - 0.1) < 0.04) transformed.xz += vec2(sin(uTime * 1.6 + ph), cos(uTime * 1.3 + ph * 1.3)) * (1.0 + gust * 3.5 * sin(dt * 9.0)) * flex;
			if (abs(kind - 0.2) < 0.04) { transformed.xz += vec2(sin(uTime * 6.0 + position.y * 0.3 + ph), cos(uTime * 5.0 + ph)) * 0.8 * (1.0 + gust * 2.5) * flex; transformed.y += sin(uTime * 7.0 + position.x * 0.5) * 0.35 * flex; }
			if (abs(kind - 0.6) < 0.04) transformed += normal * (sin(uTime * 2.0 + ph * 3.0) * 0.6 + gust * 1.6 * sin(dt * 14.0)) * flex;
			if (abs(kind - 0.7) < 0.04) { transformed.xz += vec2(sin(uTime * 11.0 + ph), cos(uTime * 9.0 + ph)) * 0.5 * flex; transformed.y += (sin(uTime * 13.0 + ph * 2.0) * 0.8 + gust * 4.0) * flex; }
			if (abs(kind - 0.9) < 0.04) transformed.xz += vec2(sin(uTime * 1.8 + position.y * 0.15 + ph), cos(uTime * 1.5 + position.y * 0.12 + ph)) * 2.0 * flex * (1.0 - gust * 0.7) - normalize(position.xz + 0.001) * gust * 3.0 * flex;`);
		s.fragmentShader = 'uniform float uTime, uClick; uniform vec3 uHit, uCiv; varying vec2 vAnim; varying vec3 vLocal;\n' + COMMON_GLSL + s.fragmentShader
			.replace('#include <color_fragment>', `#include <color_fragment>
			float xwA = vColor.a; diffuseColor.a = 1.0;
			if (xwA > 0.4 && xwA < 0.6) diffuseColor.rgb *= uCiv * 1.3;
			float kind = vAnim.y, ph = dot(vLocal.xz, vec2(0.05, 0.07));
			float dt = uTime - uClick, gust = (dt > 0.0 && dt < 3.0) ? exp(-dt * 1.6) : 0.0;
			float flow = sin(vLocal.x * 0.21 + vLocal.z * 0.13 - uTime * 1.6) * sin(vLocal.z * 0.17 - vLocal.x * 0.09 + uTime * 1.1);
			if (abs(kind - 0.4) < 0.04) {
				diffuseColor.rgb *= 0.86 + 0.18 * flow + 0.16 * smoothstep(0.75, 1.0, sin(vLocal.x * 0.4 + vLocal.z * 0.3 + uTime * 2.2));
				float d = length(vLocal.xz - uHit.xz), ring = (dt > 0.0 && dt < 3.0) ? (1.0 - smoothstep(0.0, 2.5, abs(d - dt * 40.0))) * exp(-dt * 1.2) : 0.0;
				diffuseColor.rgb += ring * 0.35;
			}
			if (abs(kind - 0.6) < 0.04) diffuseColor.rgb *= 0.9 + 0.15 * sin(uTime * 2.0 + ph * 5.0);`)
			.replace('#include <emissivemap_fragment>', `#include <emissivemap_fragment>
			float pulse = 1.0;
			if (abs(kind - 0.3) < 0.04) {
				float lit = 0.75 + 0.12 * sin(uTime * 3.0 + h21(floor(vLocal.xz * 0.3)) * 40.0) * step(0.7, h21(floor(vLocal.xz * 0.3) + 3.0));
				float d = length(vLocal - uHit), wave = (dt > 0.0 && dt < 4.0) ? smoothstep(dt * 60.0 + 8.0, dt * 60.0, d) * exp(-dt * 0.5) : 0.0;
				pulse = lit + wave * 1.6;
			}
			if (abs(kind - 0.5) < 0.04) pulse = 0.55 + 0.7 * smoothstep(-0.3, 1.0, flow) + gust * 1.5;
			if (abs(kind - 0.7) < 0.04) pulse = 0.75 + 0.3 * sin(uTime * 17.0 + ph * 9.0) * sin(uTime * 7.0) + gust * 1.2;
			if (abs(kind - 0.8) < 0.04) pulse = 0.65 + 0.4 * sin(uTime * 2.2 + ph * 3.0) + gust * 2.0;
			if (xwA < 0.25) totalEmissiveRadiance += vColor.rgb * 2.0 * pulse;`)
			.replace('#include <roughnessmap_fragment>', '#include <roughnessmap_fragment>\n if (abs(vAnim.y - 0.4) < 0.04) roughnessFactor = 0.15;');
	};
	return m;
}

// ---------------------------------------------------------------- 手绘地表（地形样张的「乙」画法：fbm 斑驳、草叶笔触、紫影暖光、格边一道深色描边；水格是会流光的水）
export const GROUND = {
	grass: [[0.24, 0.33, 0.21], [0.42, 0.50, 0.30]], forest: [[0.17, 0.25, 0.18], [0.29, 0.38, 0.25]], plains: [[0.47, 0.42, 0.26], [0.62, 0.56, 0.34]],
	sand: [[0.72, 0.58, 0.40], [0.88, 0.78, 0.56]], snow: [[0.78, 0.82, 0.90], [0.96, 0.97, 0.99]], tundra: [[0.42, 0.44, 0.36], [0.58, 0.58, 0.48]],
	marsh: [[0.20, 0.27, 0.19], [0.33, 0.38, 0.24]], rock: [[0.30, 0.28, 0.30], [0.46, 0.43, 0.44]], ash: [[0.16, 0.13, 0.14], [0.30, 0.26, 0.26]],
	jungle: [[0.10, 0.24, 0.14], [0.19, 0.36, 0.20]], cobble: [[0.26, 0.24, 0.27], [0.40, 0.37, 0.39]],
	water: [[0.05, 0.22, 0.32], [0.12, 0.45, 0.50]], sea: [[0.03, 0.14, 0.26], [0.08, 0.30, 0.42]], lake: [[0.06, 0.30, 0.36], [0.16, 0.58, 0.56]],
};
export function makeGroundMaterial(shared, kind, sun) {
	const isWater = ['water', 'sea', 'lake'].includes(kind);
	const [d, l] = GROUND[kind] ?? GROUND.grass;
	return new THREE.ShaderMaterial({
		uniforms: { uTime: shared.uTime, uSun: { value: sun }, uD: { value: new THREE.Vector3(...d) }, uL: { value: new THREE.Vector3(...l) }, uWater: { value: isWater ? 1 : 0 } },
		transparent: isWater, depthWrite: !isWater,
		vertexShader: 'varying vec3 vW; varying vec3 vN; varying vec2 vL; void main(){ vec4 w = modelMatrix * vec4(position, 1.0); vW = w.xyz; vN = normalize(mat3(modelMatrix) * normal); vL = position.xz; gl_Position = projectionMatrix * viewMatrix * w; }',
		fragmentShader: COMMON_GLSL + `uniform float uTime, uWater; uniform vec3 uSun, uD, uL; varying vec3 vW; varying vec3 vN; varying vec2 vL;
			float edgeD(vec2 p, float k){ float a = radians(k * 60.0 + 30.0); return 100.0 - dot(p, vec2(sin(a), cos(a))); }
			void main(){
				vec3 N = normalize(vN); vec2 p = vW.xz; vec3 alb; vec3 D = lin(uD), L = lin(uL);
				if (N.y < 0.5) { alb = lin(vec3(0.36,0.27,0.24)) * (0.85 + 0.15 * vn(p * 0.02)); alb *= 0.86 + 0.14 * smoothstep(0.45, 0.5, fract(vW.y * 0.06 + vn(p * 0.01) * 0.6)); }
				else if (uWater > 0.5) {
					float caust = pow(abs(sin(fbm(p * 0.012 + uTime * 0.04) * 7.0)), 8.0);
					alb = mix(D, L, smoothstep(0.35, 0.7, fbm(p * 0.0025 + uTime * 0.01))) + caust * 0.06;
					float g = 1e4; for (int i = 0; i < 6; i++) g = min(g, edgeD(vL, float(i)));
					alb = mix(alb, vec3(0.9), (1.0 - smoothstep(0.0, 3.0, abs(g - 4.0 - 1.5 * sin(uTime + p.x * 0.05)))) * 0.25);
				} else {
					alb = mix(D, L, smoothstep(0.3, 0.7, fbm(p * 0.004)));
					alb *= 0.9 + 0.2 * fbm(p * 0.0015 + 5.0);
					vec2 r = mat2(0.8, -0.6, 0.6, 0.8) * p;
					alb = mix(alb, D * 0.75, smoothstep(0.78, 0.92, vn(vec2(r.x * 0.09, r.y * 0.025))) * 0.55);
					alb = mix(alb, L * 1.12, smoothstep(0.82, 0.95, vn(p * 0.07 + 3.0)) * 0.3);
					float g = 1e4; for (int i = 0; i < 6; i++) g = min(g, edgeD(vL, float(i)));
					alb *= 1.0 - (1.0 - smoothstep(0.6, 2.2, g)) * 0.22;
				}
				float t = smoothstep(-0.05, 0.55, dot(N, uSun));
				vec3 shade = mix(vec3(0.42, 0.30, 0.55), vec3(1.05, 0.92, 0.82), t);
				gl_FragColor = vec4(alb * shade, uWater > 0.5 && N.y > 0.5 ? 0.9 : 1.0);
				#include <tonemapping_fragment>
				#include <colorspace_fragment>
			}`,
	});
}
