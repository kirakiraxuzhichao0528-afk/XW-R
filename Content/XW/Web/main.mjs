// 网页界面层的入口（第一版落地 L9a-1 起）：连上游戏、挂各块面板。面板一块一个模块，放 panels/
import { ready, onDev, log } from './xw.mjs';
import { mountMainHud } from './panels/main-hud.mjs';
import { mountMemorials } from './panels/memorials.mjs';
import { mountEdicts } from './panels/edicts.mjs';
import { mountOracle } from './panels/oracle.mjs';
import { mountPerson } from './panels/person.mjs';
import { mountCity } from './panels/city.mjs';
import { mountRegime } from './panels/regime.mjs';
import { mountDiplo } from './panels/diplo.mjs';
import { mountExplore } from './panels/explore.mjs';
import { mountTalk } from './panels/talk.mjs';
import { mountSack } from './panels/sack.mjs';
import { mountDeal } from './panels/deal.mjs';
import { mountStory } from './panels/story.mjs';
import { mountEra } from './panels/era.mjs';
import { mountCourt } from './panels/court.mjs';
import { mountReport } from './panels/report.mjs';
import { mountLog } from './panels/log.mjs';
import { mountEnding } from './panels/ending.mjs';
import { mountTile } from './panels/tile.mjs';
import { mountPromote } from './panels/promote.mjs';
import { mountMarket } from './panels/market.mjs';
import { mountStarChart } from './panels/starchart.mjs';
import { mountNotice } from './panels/notice.mjs';
import { mountOpening } from './panels/opening.mjs';
import { mountShell, mountPrefs } from './panels/shell.mjs';

const root = document.getElementById('ui');
const memorials = mountMemorials(root);   // L9a-3：奏章全屏页（游戏里所有打开奏章的入口都转到这里）
onDev('memo', on => memorials.show(on));  // 开发命令 XW.Web demo memo [off]
const edicts = mountEdicts(root);         // L9a-4：敕令全屏页
onDev('edicts', on => edicts.show(on));
const oracle = mountOracle(root);         // L9a-5：神谕全屏页（三选一是闪卡）
onDev('oracle', on => oracle.show(on));
const person = mountPerson(root);         // L9a-6：左下人物卡与人物页（选中一个人时出卡，点「人物页」开整页）
onDev('person', on => person.show(on));
const city = mountCity(root);             // L9a-7：城市页（选中本国的城时游戏打开）
onDev('city', on => city.show(on));
const regime = mountRegime(root);         // L9a-8：体制与朝廷页（一页看全）
onDev('regime', on => regime.show(on));
const diplo = mountDiplo(root);           // L9a-9：外交页（谈判桌点「交易」才打开）
onDev('diplo', on => diplo.show(on));
const explore = mountExplore(root);       // L9a-11：探索页
onDev('explore', on => explore.show(on));
const talk = mountTalk(root);             // L9a-11：召见对话（开了新的一场自己打开）
onDev('talk', on => talk.show(on));
const deal = mountDeal(root);             // L9a-9 补：谈判桌（外交页点「交易」时打开，压在外交页上）
onDev('deal', on => deal.show(on));
mountSack(root);                          // L9a-12：城破处置（刚攻下的城自己弹，选完才能做别的）
const story = mountStory(root);           // L9a-13：剧情全屏（C1 乙）
onDev('story', on => story.show(on));
mountEra(root);                           // L9a-13：时代全屏布告（进新时代那一回合弹一次）
mountReport(root);                        // 2.0 落地 C2-2：年报（每进一个新回合弹一次）
mountCourt(root);                         // 2.0 落地 C1-11：临世的最小页面（在临世里自动开；预览加 #court）
const logPage = mountLog(root);           // L9a-13：日志页（L 键；布告、编年史、剧情、战报）
onDev('log', on => logPage.show(on));
mountEnding(root);                        // L9a-13：结局（本朝史一段一页 → 结束画面，失败画面开了自己打开）
const tileCard = mountTile(root);         // L9a-14 补：地图右键「看这一格」小卡
onDev('tile', on => tileCard.show(on));

mountNotice(root);                        // L9a-16：布告卡与顾问卡（原 Slate），有就自己出
const starChart = mountStarChart(root);   // L9c 界面统一更新 U7：三维星位图（游戏调 __xw.open('stars')）
onDev('stars', on => starChart.show(on));
const market = mountMarket(root);         // L9c 界面统一更新 U6：集市页（买 / 卖·寄卖 / 拍卖会）；拍卖会结果卡自己弹
onDev('market', on => market.show(on));
const forge = mountPromote(root);         // L9a-15：晋升与打造弹窗（游戏打开时自己弹）
onDev('promote', on => forge.promote.show(on));
onDev('craft', on => forge.craft.show(on));
onDev('trial', on => forge.trial.show(on));
mountOpening(root);                       // L9a-15：选首都的说明与确认卡、亚当之子选人卡（开局两步，有就自己打开）
mountShell(root, 'game');                 // L9a-15：暂停菜单（存读档、设置、光照与天空；Esc 打开时自己弹）
mountPrefs();                             // L9a-15：减少动态

ready.then(mode => {
  log('web ui ready: ' + mode);
  mountMainHud(root);   // L9a-2：右侧朝政入口、世界动向、结束回合缎带、心声圆钮
  if (mode === 'preview' && location.hash === '#memo') memorials.show(true);   // 浏览器预览：index.html#memo
  if (mode === 'preview' && location.hash === '#edicts') edicts.show(true);
  if (mode === 'preview' && location.hash === '#oracle') oracle.show(true);
  if (mode === 'preview' && location.hash === '#city') city.show(true);
  if (mode === 'preview' && location.hash === '#regime') regime.show(true);
  if (mode === 'preview' && location.hash === '#diplo') diplo.show(true);
  if (mode === 'preview' && location.hash === '#explore') explore.show(true);
  if (mode === 'preview' && location.hash === '#deal') deal.show(true);
  if (mode === 'preview' && location.hash === '#story') story.show(true);
  if (mode === 'preview' && location.hash === '#log') logPage.show(true);
  if (mode === 'preview' && location.hash === '#market') market.show(true);
  if (mode === 'preview' && location.hash === '#stars') starChart.show(true);
});
