// three.js 模型库的目录（导出脚本和预览页都从这里读；浏览器列不了目录，所以手写）。
// 名字与 /Game/XW/Prim/Meshes/<名字> 一致（MapDecor.csv、WonderLook.csv 按名字引用）。
import yurt from './yurt.mjs';
import { DECOR } from './decor.mjs';
import { HOUSES } from './houses.mjs';
import { NW_SANCTUARY } from './nw_sanctuary.mjs';
import { NW_BOUNTY } from './nw_bounty.mjs';
import { NW_AFTERGLOW } from './nw_afterglow.mjs';
import { NW_REVELATION } from './nw_revelation.mjs';
import { NW_SANCTUARY2 } from './nw_sanctuary2.mjs';
import { NW_CALAMITY } from './nw_calamity.mjs';
import { CW_ANCIENT } from './cw_ancient.mjs';
import { CW_CLASSICAL } from './cw_classical.mjs';
import { CW_STEAM } from './cw_steam.mjs';
import { NW_GROUND } from './nw_ground.mjs';
import { GROUPS } from './groups.mjs';
import { FEATURES } from './features.mjs';
import { DISTRICTS } from './districts.mjs';
import { BUILDINGS_ANCIENT } from './buildings_ancient.mjs';
import { BUILDINGS_CLASSICAL } from './buildings_classical.mjs';
import { BUILDINGS_CIVIC } from './buildings_civic.mjs';
import { HOUSES_CLASSICAL } from './houses_classical.mjs';
import { IMPROVEMENTS } from './improvements.mjs';
import { FX_MESHES } from './fx_meshes.mjs';

export const MODELS = [...DECOR, ...GROUPS, ...FEATURES, ...DISTRICTS, ...BUILDINGS_ANCIENT, ...BUILDINGS_CLASSICAL, ...BUILDINGS_CIVIC, ...HOUSES, ...HOUSES_CLASSICAL, ...IMPROVEMENTS, yurt, ...NW_SANCTUARY, ...NW_BOUNTY, ...NW_AFTERGLOW, ...NW_REVELATION, ...NW_SANCTUARY2, ...NW_CALAMITY, ...CW_ANCIENT, ...CW_CLASSICAL, ...CW_STEAM, ...NW_GROUND, ...FX_MESHES];
