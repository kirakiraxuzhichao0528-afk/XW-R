// 网页界面层的入口（第一版落地 L9a-1 起）：连上游戏、挂各块面板。面板一块一个模块，放 panels/
import { ready, onDev, log } from './xw.mjs';
import { mountMemoTrial } from './panels/memo-trial.mjs';
import { mountMainHud } from './panels/main-hud.mjs';

const root = document.getElementById('ui');
const memoTrial = mountMemoTrial(root);
onDev('memo', on => memoTrial.show(on));

ready.then(mode => {
  log('web ui ready: ' + mode);
  mountMainHud(root);   // L9a-2：右侧朝政入口、世界动向、结束回合缎带、心声圆钮
});
