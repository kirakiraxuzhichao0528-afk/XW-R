// three.js 模型库的目录（导出脚本和预览页都从这里读；浏览器列不了目录，所以手写）。
// 名字与 /Game/XW/Prim/Meshes/<名字> 一致；与 Scripts/gen_prim_models.py 同名的，导入时以这里为准（M-2 迁完后 Python 那份退役）。
import yurt from './yurt.mjs';
import { humpA, humpB } from './danxia_hump.mjs';

export const MODELS = [yurt, humpA, humpB];
