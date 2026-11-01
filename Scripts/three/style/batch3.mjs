// 画风重做 · 第 3 批（DevDocs/5-Flow/Plans/方案草稿/画风重做-第2至9批.md）：神的专属区域、神的特色楼。
// 专属区域 = 被替换那种通用区域的主体，叠上这位神的母题（美术总纲第四节丙表）；神的东西可以不对称（A1-05）。
// 特色楼 = 那一档主体 + 母题 + 一件标志物。内城的特色挂件（达贡浴场、蛇巢粮仓、格赫罗斯像、万门城墙）在 build.mjs 的 cityCenter。
import { THREE, C, T, Batch, jitter, rng, halo, plight } from './kit.mjs';
import { GOLD, shade, masonryBox, masonryDrum, tiledGable, coneRoof, finial, archWindow, column, statue, obelisk, brazier, eyeSigil, cultBanner, tentacleSpiral, tentacleCurl, skull, runeRing, redCandles, holySite, campus } from './build.mjs';
import { barracks, forge, market, harbor, grove, council, bardPlaza } from './batch1.mjs';
import { arena } from './batch2.mjs';

const BASALT = [0x2e2630, 0x3e3440, 0x241c26], LAVA = 0xff5a1a, TEAL = 0x2f8f9c, YELLOW = 0xe0b030, YELLOW_DK = 0xa87a18, ICE = 0xcfe8f4, ICE_DK = 0x8ab8d8, VIOLET = 0x6a3aa0;

// 一座主体的范围（米）：用来把母题件摆在主体周围与顶上
// 只算高出地砖的部分（y > 0.12），格子地砖与旗杆脚不算
function extent(g) {
	g.updateMatrixWorld(true); const b = new THREE.Box3(), v = new THREE.Vector3();
	g.traverse(o => { if (!o.isMesh || !o.geometry) return; const p = o.geometry.attributes.position; for (let i = 0; i < p.count; i += 3) { v.fromBufferAttribute(p, i).applyMatrix4(o.matrixWorld); if (v.y > 0.12) b.expandByPoint(v); } });
	if (b.isEmpty()) b.set(new THREE.Vector3(-0.5, 0, -0.5), new THREE.Vector3(0.5, 0.5, 0.5));
	return b;
}

// ---------- 九位神的母题件 ----------
const MOTIF = {
	// 犹格（门）：正面一层套一层的拱门（门中门），屋顶上浮一串金球
	yog(B, g, e, r) {
		const z = e.max.z - 0.06, y = 0.006;
		for (let k = 0; k < 4; k++) { const w = 0.36 - k * 0.07, h = 0.5 - k * 0.09, a = new THREE.Shape(); a.moveTo(-w / 2, 0); a.lineTo(-w / 2, h - w / 2); a.absarc(0, h - w / 2, w / 2, Math.PI, 0, true); a.lineTo(w / 2, 0); a.lineTo(w / 2 - 0.03, 0); a.lineTo(w / 2 - 0.03, h - w / 2); a.absarc(0, h - w / 2, w / 2 - 0.03, 0, Math.PI, false); a.lineTo(-w / 2 + 0.03, 0);
			B.add(k % 2 ? GOLD : C.stone3, new THREE.ExtrudeGeometry(a, { depth: 0.02, bevelEnabled: false, curveSegments: 10 }), T(0, y, z - k * 0.03)); }
		B.add({ col: VIOLET, emi: true }, new THREE.PlaneGeometry(0.12, 0.2), T(0, y + 0.1, z - 0.1));
		for (let k = 0; k < 7; k++) { const a = k / 7 * 6.28, rr = 0.06 + (k % 3) * 0.04; B.add(GOLD, new THREE.SphereGeometry(0.03 + (k % 3) * 0.012, 10, 8), T(Math.cos(a) * rr, e.max.y + 0.12 + (k % 4) * 0.05, (e.min.z + e.max.z) / 2 + Math.sin(a) * rr)); }
		const h = halo(0xffd890, 0.7, 'lamp'); h.position.set(0, e.max.y + 0.18, (e.min.z + e.max.z) / 2); g.add(h);
	},
	// 达贡（海）：台基外一圈潮池、贝壳与藤壶、珊瑚、门前一只大贝
	deep(B, g, e, r) {
		for (let k = 0; k < 10; k++) { const a = Math.PI * 0.1 + k / 9 * Math.PI * 0.8, x = Math.cos(a) * 0.82, z = Math.sin(a) * 0.82 * 0.9; B.add({ col: TEAL, snow: false }, new THREE.CylinderGeometry(0.09, 0.09, 0.006, 10), T(x, 0.008, z)); }
		for (let k = 0; k < 16; k++) B.add(r() < 0.5 ? C.bone : 0xd8c8b8, new THREE.SphereGeometry(0.016, 6, 4), T(e.min.x + r() * (e.max.x - e.min.x), 0.1 + r() * 0.35, e.max.z - 0.02, 0, 0, 0, 1.3, 0.8, 0.6));
		for (let k = 0; k < 5; k++) { const x = -0.7 + r() * 1.4; B.add(k % 2 ? C.coral_pink : C.coral_org, jitter(new THREE.ConeGeometry(0.03, 0.12, 5), 0.01, k), T(x, 0.12, 0.72 - Math.abs(x) * 0.3)); }
		const shell = new THREE.SphereGeometry(0.12, 12, 6, 0, Math.PI, 0, Math.PI / 2);
		B.add(0xe8c8b0, shell, T(0.45, 0.006, e.max.z + 0.05, -Math.PI / 2, 0, 0));
		for (let k = 0; k < 7; k++) B.add(0xc8a890, new THREE.BoxGeometry(0.006, 0.12, 0.004), T(0.45 + Math.cos(Math.PI * k / 6) * 0.06, 0.07 + Math.sin(Math.PI * k / 6) * 0.06, e.max.z + 0.05, 0, 0, Math.PI * k / 6 - Math.PI / 2));
	},
	// 克图格亚（火）：玄武岩块、地面熔岩缝（自发光）、四周火盆、屋顶冒余烬
	ember(B, g, e, r) {
		for (let k = 0; k < 9; k++) { const a = r() * 6.28, rr = 0.7 + r() * 0.15; B.add(BASALT[k % 3], jitter(new THREE.CylinderGeometry(0.035, 0.045, 0.12 + r() * 0.15, 6), 0.008, k), T(Math.cos(a) * rr, 0.1, Math.sin(a) * rr * 0.9)); }
		for (let k = 0; k < 6; k++) { let x = -0.6 + r() * 1.2, z = 0.5 + r() * 0.3; for (let s = 0; s < 4; s++) { const nx = x + (r() - .5) * 0.12, nz = z + (r() - .5) * 0.08; B.add({ col: LAVA, emi: true }, new THREE.BoxGeometry(Math.hypot(nx - x, nz - z) + 0.01, 0.004, 0.012), T((x + nx) / 2, 0.008, (z + nz) / 2, 0, -Math.atan2(nz - z, nx - x), 0)); x = nx; z = nz; } }
		for (const [x, z] of [[-0.6, 0.45], [0.6, 0.45], [-0.6, -0.4], [0.6, -0.4]]) brazier(B, g, x, 0.006, z, 1.2);
		const l = plight(LAVA, 1.2, 3); l.position.set(0, e.max.y + 0.1, 0); g.add(l);
	},
	// 格赫罗斯（眼）：正面一排石像（脸上一只眼）、顶上一只大石眼
	gaze(B, g, e, r) {
		for (let k = 0; k < 5; k++) { const x = -0.56 + k * 0.28; if (Math.abs(x) < 0.12) continue; statue(B, x, 0.006, 0.74 - Math.abs(x) * 0.25, 0, C.stone2); eyeSigil(B, g, x, 0.006 + 0.27, 0.74 - Math.abs(x) * 0.25 + 0.03, 0, 0.25, false); }
		const cz = (e.min.z + e.max.z) / 2, y = e.max.y + 0.08;
		B.add(C.stone2, new THREE.SphereGeometry(0.1, 14, 10), T(0, y, cz, 0, 0, 0, 1.2, 0.8, 0.8));
		B.add(C.eye_white, new THREE.SphereGeometry(0.06, 12, 8), T(0, y, cz + 0.06, 0, 0, 0, 1.2, 0.8, 0.4));
		B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.025, 10, 8), T(0, y, cz + 0.085));
		const h = halo(C.red_glow, 0.5, 'eye'); h.position.set(0, y, cz + 0.1); g.add(h);
	},
	// 伊格（鳞）：两根盘蛇石柱、地面层层剥落的蜕皮、鳞纹圆盘
	scale(B, g, e, r) {
		for (const s of [-1, 1]) { const x = s * 0.6, z = 0.5; column(B, x, 0.006, z, 0.5, 0.03, C.stone3); tentacleSpiral(B, x, 0.006, z, 0.05, 0.5, 2.6, 0x4f8a3a, 0.018); B.add(0x4f8a3a, new THREE.SphereGeometry(0.03, 8, 6), T(x, 0.6, z + 0.03, 0, 0, 0, 1, 0.7, 1.5)); B.add({ col: C.red_glow, emi: true }, new THREE.SphereGeometry(0.006, 6, 4), T(x + 0.012, 0.61, z + 0.07)); }
		for (let k = 0; k < 6; k++) { const a = r() * 6.28, rr = 0.55 + r() * 0.2; B.add({ col: 0xd8d0a8, ds: true }, new THREE.CylinderGeometry(0.03, 0.04, 0.12, 8, 1, true), T(Math.cos(a) * rr, 0.08, Math.sin(a) * rr * 0.85, 0, a, 1.4)); }
		for (let k = 0; k < 12; k++) { const a = k / 12 * 6.28; B.add(k % 2 ? 0x4f8a3a : 0x3a6a2e, new THREE.CylinderGeometry(0.035, 0.035, 0.006, 6), T(Math.cos(a) * 0.12, 0.008, 0.62 + Math.sin(a) * 0.08)); }
	},
	// 克苏鲁（梦）：门前斜插半沉的石柱、海藻、一滩青水、歪着的青铜环
	slumber(B, g, e, r) {
		B.add({ col: TEAL, snow: false }, new THREE.CylinderGeometry(0.32, 0.32, 0.006, 18), T(0.1, 0.008, 0.6, 0, 0, 0, 1.4, 1, 0.7));
		for (let k = 0; k < 4; k++) { const x = -0.6 + k * 0.4; B.add(C.stone2, new THREE.BoxGeometry(0.07, 0.36, 0.07), T(x, 0.2, 0.55 + (k % 2) * 0.1, 0.25 * (k % 2 ? 1 : -1), 0, 0.3 * (k - 1.5))); for (let m = 0; m < 3; m++) B.add(C.seaweed, new THREE.ConeGeometry(0.01, 0.12, 4), T(x + (m - 1) * 0.02, 0.32, 0.58 + (k % 2) * 0.1, 0, 0, Math.PI + 0.3)); }
		B.add(0x2f6a70, new THREE.TorusGeometry(0.12, 0.016, 6, 18, Math.PI * 1.5), T(0, e.max.y * 0.6, e.max.z + 0.02, 0, 0, 0.4));
		for (let k = 0; k < 14; k++) { const x = e.min.x + r() * (e.max.x - e.min.x), hh = 0.05 + r() * 0.08; B.add(C.seaweed, new THREE.ConeGeometry(0.01, hh, 4), T(x, e.max.y * 0.55 - hh / 2, e.max.z + 0.01, 0, 0, Math.PI)); }
	},
	// 撒托古亚（冰）：冰晶簇、冻在冰里的茧、屋顶一层霜
	torpor(B, g, e, r) {
		for (let k = 0; k < 8; k++) { const a = r() * 6.28, rr = 0.62 + r() * 0.2, x = Math.cos(a) * rr, z = Math.sin(a) * rr * 0.85; for (let m = 0; m < 3; m++) B.add({ col: m ? ICE : ICE_DK, snow: false }, new THREE.ConeGeometry(0.025, 0.12 + r() * 0.1, 5), T(x + (m - 1) * 0.03, 0.12, z, (r() - .5) * 0.5, 0, (r() - .5) * 0.5)); }
		for (const s of [-1, 1]) { B.add({ col: ICE, snow: false }, new THREE.BoxGeometry(0.16, 0.26, 0.14), T(s * 0.5, 0.2, 0.55, 0, s * 0.3, 0)); B.add(0x8a6a8a, new THREE.SphereGeometry(0.05, 10, 8), T(s * 0.5, 0.2, 0.55, 0, 0, 0, 0.8, 1.6, 0.8)); }
		B.add({ col: 0xeef4fa, snow: false }, new THREE.BoxGeometry(e.max.x - e.min.x - 0.1, 0.02, 0.1), T((e.min.x + e.max.x) / 2, e.max.y - 0.02, (e.min.z + e.max.z) / 2));
		for (let k = 0; k < 10; k++) { const x = e.min.x + 0.1 + k * (e.max.x - e.min.x - 0.2) / 9, hh = 0.04 + (k % 3) * 0.02; B.add({ col: ICE, snow: false }, new THREE.ConeGeometry(0.007, hh, 4), T(x, e.max.y * 0.5 - hh / 2, e.max.z, 0, 0, Math.PI)); }
	},
	// 伊塔库亚（风）：几根高杆挂长风幡、羽毛、一座高脚瞭望台
	wind(B, g, e, r) {
		for (const [x, z] of [[-0.66, 0.4], [0.66, 0.4], [-0.55, -0.5], [0.55, -0.5]]) {
			B.add(C.wood_dk, new THREE.CylinderGeometry(0.008, 0.01, 0.8, 5), T(x, 0.47, z));
			for (let k = 0; k < 3; k++) B.add({ col: [C.cream, C.occult, 0x6a8ab0][k], ds: true, snow: false }, new THREE.PlaneGeometry(0.03, 0.3), T(x + 0.02, 0.75 - k * 0.04, z, 0, 0, 1.2 + k * 0.1));
			for (let k = 0; k < 3; k++) B.add(0xe8e0d0, new THREE.ConeGeometry(0.01, 0.06, 4), T(x, 0.85 + k * 0.01, z, 0.3, k * 2, 0.4));
		}
		const x = 0.5, z = -0.15;
		for (const [dx, dz] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) B.add(C.wood, new THREE.CylinderGeometry(0.008, 0.01, 0.7, 5), T(x + dx * 0.06, 0.4, z + dz * 0.06));
		B.add(C.wood_lt, new THREE.BoxGeometry(0.18, 0.02, 0.18), T(x, 0.76, z));
		B.add(C.cream, new THREE.ConeGeometry(0.1, 0.14, 8), T(x, 0.84, z));
	},
	// 哈斯塔（黄）：黄色帷幔、正面挂一张面具、颓靡的金饰
	yellow(B, g, e, r) {
		const z = e.max.z + 0.01;
		for (let k = 0; k < 6; k++) { const x = e.min.x + 0.08 + k * (e.max.x - e.min.x - 0.16) / 5; B.add({ col: k % 2 ? YELLOW : YELLOW_DK, ds: true, snow: false }, new THREE.PlaneGeometry(0.09, 0.3), T(x, e.max.y * 0.55, z)); B.add(GOLD, new THREE.TorusGeometry(0.02, 0.004, 4, 10), T(x, e.max.y * 0.55 + 0.15, z + 0.005)); }
		const my = e.max.y * 0.75;
		B.add(0xf2ead8, new THREE.SphereGeometry(0.1, 14, 10, 0, Math.PI), T(0, my, z + 0.01, 0, 0, 0, 1, 1.25, 0.4));
		for (const s of [-1, 1]) B.add(C.ink, new THREE.SphereGeometry(0.018, 8, 6), T(s * 0.035, my + 0.02, z + 0.045, 0, 0, s * 0.4, 1.4, 0.6, 0.5));
		B.add(C.ink, new THREE.BoxGeometry(0.05, 0.006, 0.01), T(0, my - 0.06, z + 0.04));
		for (let k = 0; k < 5; k++) B.add(GOLD, new THREE.ConeGeometry(0.012, 0.06, 4), T(-0.08 + k * 0.04, my + 0.13, z + 0.02));
	},
};
export const PATHWAYS = { 'Path.Yog': 'yog', 'Path.Deep': 'deep', 'Path.Ember': 'ember', 'Path.Gaze': 'gaze', 'Path.Scale': 'scale', 'Path.Slumber': 'slumber', 'Path.Torpor': 'torpor', 'Path.Wind': 'wind', 'Path.Yellow': 'yellow' };

/** 在一座主体上叠神的母题：g 是建好的主体，god 是 MOTIF 的键 */
export function godTouch(g, god, seed = 1) {
	const B = new Batch(), e = extent(g);
	MOTIF[god](B, g, e, rng(seed));
	B.into(g); return g;
}

// ---------- 神的专属区域（GodDistricts.csv）：被替换那种的主体 + 母题 ----------
export const GOD_DISTRICTS = [
	['GateSanctum', 'HolySite', 'yog', '门扉圣所', (t, civ) => holySite({ tier: t, civ })],
	['DeepSanctum', 'HolySite', 'deep', '深潮圣所', (t, civ) => holySite({ tier: t, civ })],
	['EmberHall', 'Encampment', 'ember', '余烬英灵殿', (t, civ) => barracks({ tier: t, civ })],
	['StoneEyeAcademy', 'Campus', 'gaze', '石眼学院', (t, civ) => campus({ tier: t, civ })],
	['SerpentGrove', 'Preserve', 'scale', '毒蛇林', (t, civ) => grove({ tier: t, civ })],
	['DreamBay', 'Harbor', 'slumber', '沉梦海湾', (t, civ) => harbor({ tier: t, civ })],
	['HibernationVault', 'Workshop', 'torpor', '冬眠地窟', (t, civ) => forge({ tier: t, civ })],
	['WindHunt', 'Arena', 'wind', '风猎场', (t, civ) => arena({ tier: t, civ })],
	['YellowTheater', 'BardPlaza', 'yellow', '黄衣剧场', (t, civ) => bardPlaza({ tier: t, civ })],
];
export function godDistrict(id, tier, civ) {
	const [, , god, , make] = GOD_DISTRICTS.find(d => d[0] === id);
	return godTouch(make(tier, civ), god, tier * 7 + id.length);
}

// ---------- 神的特色楼（替换远古那栋，区域到 1 档时整座换成它） ----------
// 梦殿（克苏鲁，替换祷石）：圣堂 1 档 + 沉梦母题 + 斜沉的副殿
// 哈斯塔书阁（替换藏书室）：学院 1 档 + 黄衣母题 + 黄色圆顶书阁
// 猎风营（伊塔库亚，替换长厅）：军营 1 档 + 风母题
// 焚炉（克图格亚，替换铁匠铺）：铁匠街 1 档 + 火母题 + 一座高炉
// 静眠林（撒托古亚，替换心树）：神木林 1 档 + 冰母题
export function godBuilding(id, civ) {
	const C2 = civ;
	if (id === 'DreamHall') {   // 斜沉的副殿：子组绕自己的脚歪 7°
		const g = godTouch(holySite({ tier: 1, god: 'dream', civ: C2 }), 'slumber', 3), B = new Batch(), sub = new THREE.Group();
		masonryBox(B, 0, 0, 0, 0.26, 0.3, 0.22, [C.stone2, C.stone, C.stone_dk], 9, 0.06);
		tiledGable(B, 0, 0, 0, 0.28, 0.24, 0.3, 0.12, C.slate, { rows: 2, t: 0.02, over: 0.03, scallop: false });
		B.into(sub); sub.position.set(-0.56, 0.04, -0.38); sub.rotation.z = 0.12; g.add(sub); return g;
	}
	if (id === 'YellowLibrary') {
		const g = godTouch(campus({ tier: 1, civ: C2 }), 'yellow', 5), B = new Batch();
		masonryDrum(B, -0.52, 0.006, 0.3, 0.14, 0.3, 12, [0xd8b878, 0xc8a060, 0xe0c890], 11, 0.06);
		B.add(YELLOW, new THREE.SphereGeometry(0.16, 14, 7, 0, 6.28, 0, Math.PI / 2), T(-0.52, 0.366, 0.3));
		finial(B, -0.52, 0.53, 0.3, 0.8);
		for (let k = 0; k < 4; k++) { const a = k / 4 * 6.28 + 0.4; archWindow(B, -0.52 + Math.sin(a) * 0.141, 0.16, 0.3 + Math.cos(a) * 0.141, a, 0.04, 0.09, GOLD); }
		B.into(g); return g;
	}
	if (id === 'WindLodge') return godTouch(barracks({ tier: 1, civ: C2 }), 'wind', 7);
	if (id === 'EmberForge') {
		const g = godTouch(forge({ tier: 1, civ: C2 }), 'ember', 9), B = new Batch();
		masonryDrum(B, 0.5, 0.006, -0.42, 0.14, 0.62, 10, BASALT, 13, 0.07);
		B.add(BASALT[1], new THREE.CylinderGeometry(0.08, 0.14, 0.18, 10), T(0.5, 0.77, -0.42));
		B.add({ col: LAVA, emi: true }, new THREE.CylinderGeometry(0.07, 0.07, 0.01, 10), T(0.5, 0.865, -0.42));
		B.add({ col: LAVA, emi: true }, new THREE.CircleGeometry(0.06, 10), T(0.5, 0.2, -0.42 + 0.141));
		const h = halo(LAVA, 0.9, 'lamp'); h.position.set(0.5, 0.9, -0.42); g.add(h);
		B.into(g); return g;
	}
	if (id === 'SlumberGrove') return godTouch(grove({ tier: 1, civ: C2 }), 'torpor', 15);
	throw new Error('unknown god building ' + id);
}
