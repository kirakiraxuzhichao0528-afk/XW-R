# three.js 附加库（r180）

从 `https://cdn.jsdelivr.net/npm/three@0.180.0/examples/jsm/` 原样下载（2026-11-01，用户同意），版本与 `../three.module.js` 一致（REVISION 180）；许可同 `../LICENSE`（MIT）。

只改了一处：`from 'three'` 换成 `from '../../three.module.js'`（游戏网页层没有 importmap）。升级 three.js 时这里要一起换同版本。

| 目录 | 文件 | 用在哪 |
| --- | --- | --- |
| `postprocessing/` | EffectComposer、RenderPass、ShaderPass、MaskPass、Pass、UnrealBloomPass、OutputPass | 星位图的辉光 |
| `shaders/` | CopyShader、LuminosityHighPassShader、OutputShader | 上面几个用到 |
| `lines/` | LineSegments2、LineSegmentsGeometry、LineMaterial | 星位图的粗线、虚线 |
