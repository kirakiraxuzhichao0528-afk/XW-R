// 前台主菜单（front.html）与开局向导（setup.html）的入口（第一版落地 L9a-15）：只挂外壳那几块，局内面板不挂。局内入口是 index.html → main.mjs
import { ready, log } from './xw.mjs';
import { mountShell, mountPrefs } from './panels/shell.mjs';
import { mountWizard } from './panels/wizard.mjs';

const root = document.getElementById('ui');
const setup = /setup\.html$/.test(location.pathname);
if (setup) mountWizard(root);       // 开局向导（地图、美术）
else mountShell(root, 'front');     // 主菜单（继续、新游戏、读档、工坊、设置、退出）
mountPrefs();
ready.then(mode => log('web ui ready (' + (setup ? 'setup' : 'front') + '): ' + mode));
