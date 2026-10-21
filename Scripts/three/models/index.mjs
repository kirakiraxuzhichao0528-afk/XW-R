// three.js 模型库的目录（导出脚本和预览页都从这里读；浏览器列不了目录，所以手写）。
// 名字与 /Game/XW/Prim/Meshes/<名字> 一致（MapDecor.csv、WonderLook.csv 按名字引用）。
import yurt from './yurt.mjs';
import { humpA, humpB } from './danxia_hump.mjs';
import { DECOR } from './decor.mjs';
import { HOUSES } from './houses.mjs';
import { WONDERS } from './wonders.mjs';
import { WONDERS2 } from './wonders2.mjs';
import { GROUPS } from './groups.mjs';
import { FEATURES } from './features.mjs';
import { DISTRICTS } from './districts.mjs';
import { BUILDINGS_ANCIENT } from './buildings_ancient.mjs';
import { BUILDINGS_CLASSICAL } from './buildings_classical.mjs';
import { HOUSES_CLASSICAL } from './houses_classical.mjs';
import { IMPROVEMENTS } from './improvements.mjs';

export const MODELS = [...DECOR, ...GROUPS, ...FEATURES, ...DISTRICTS, ...BUILDINGS_ANCIENT, ...BUILDINGS_CLASSICAL, ...HOUSES, ...HOUSES_CLASSICAL, ...IMPROVEMENTS, yurt, ...WONDERS, ...WONDERS2, humpA, humpB];
