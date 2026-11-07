"""
Build the 2.0 redesign mind map from the card headers plus a hand-written audit overlay.

Output (DevDocs/5-Flow/Plans/方案草稿/思维导图/):
  虚无之前2.0-重构.xmind   XMind file: content.json (Zen) and content.xml (XMind 8) in one zip
  虚无之前2.0-重构.mm      FreeMind XML
  虚无之前2.0-重构.md      plain outline

Tags are written three ways so they survive an import that drops some of them:
a text prefix, a marker or icon, and (in .mm) a text color.

Usage: py -3 Scripts/build_redesign_mindmap.py
"""
import json
import pathlib
import re
import uuid
import xml.etree.ElementTree as ET
import zipfile
from xml.sax.saxutils import escape, quoteattr

ROOT = pathlib.Path(__file__).resolve().parent.parent
CARDS = ROOT / 'DevDocs/2-Systems'
PLANS = ROOT / 'DevDocs/5-Flow/Plans/方案草稿'
OUT = PLANS / '思维导图'
STEM = '虚无之前2.0-重构'

TAGS = {  # order = severity
    '冲突': ('flag-red', 'messagebox_warning', '#C00000'),
    '待定': ('flag-orange', 'help', '#D97000'),
    '待对齐': ('flag-yellow', 'pencil', '#8A7400'),
    '提议': ('flag-blue', 'idea', '#1F5FBF'),
    '待关': ('flag-gray', 'button_cancel', '#666666'),
}
TAG_RANK = {t: i for i, t in enumerate(TAGS)}


def N(title, *children, tag=None):
    return {'t': title, 'tag': tag, 'c': [c for c in children if c]}


def C(text): return N(text, tag='冲突')
def D(text): return N(text, tag='待定')
def A(text): return N(text, tag='待对齐')
def P(text): return N(text, tag='提议')
def X(text): return N(text, tag='待关')


# ---------------------------------------------------------------- per-card audit overlay
OVERLAY = {
    # COURT
    'AGENT.Obedience': [A('Q-136 侦察的派遣多半被推脱：下放后看规则兜底怎么接')],
    'COURT.CourtDay': [D('第一朝开局就开，但那时城里只有主角，任命谁（问题 1）'), A('一朝次序没写选树；提议放密诏之后、确认页之前')],
    'COURT.Edicts': [D('指派功能占不占敕令次数（问题 3）'), A('查办写开局查账，但户房第 2 阶才有；改第 2 阶开放')],
    'BASE.Weights': [C('D6 标留，但方针已删：卡名和 13 处规则都写方针；要改成读国策的倾向')],
    'LAND.Government': [A('整张改成机构阶梯：卡名、22 个文件 129 处调用'), A('Q-064 职位空缺要不要惩罚：随官职重定')],
    'LAND.Governor': [P('首都城主是主角，排产靠手动指派（用户定，见敕令第十节）')],
    'COURT.Authority': [X('Q-137 探查因精力不够没派成：精力已删')],
    'DRIVE.PlayerEvents': [A('Q-115 准了以后再拨：拨款改差事运银后要重看')],
    'COURT.Dialogue': [],
    # STORY
    'BASE.Chronicle': [A('D6 标留，但种类里有神选、神谕、被注视；注视要藏着，不能再公开记')],
    'BASE.Story': [A('Q-141 线索没有读方：重写剧情时定')],
    # DRIVE
    'DRIVE.RuleAI': [C('用户定功能前期手动指派、没指派就停；D7-1「日常从第 1 天就由下面办」和这里「日常自办」要改'), X('Q-087 几乎不派专家：专家这个身份没了'), X('Q-140 研究停在低分的星：抽牌和星河都删了'), A('Q-128、Q-136、Q-139 留给 AI 简化')],
    'DRIVE.Commands': [P('加动词：指派、托管、改旨')],
    'DRIVE.PlayerInput': [A('Q-123 精简玩家操作：两个入口定了以后大半作废，逐条看')],
    # ECON
    'LAND.Yields': [P('楼占了格不出地形产出（这句是提议）'), A('工钱：专家工钱 4.9 万没了，市民工钱改由城库出，落地前算')],
    'LAND.Districts': [A('Q-019、Q-023、Q-068 都按区域和政体写，要重写或关'), A('D7-6 还写议政厅、圣堂区、商业区等旧名')],
    'LAND.Adjacency': [X('Q-069 相邻加成补齐：相邻删了'), A('整张作废的时机 D8 定')],
    'LAND.City': [A('D6 标留：还读政体（5 处）')],
    'LAND.CityGrowth': [P('新建的城：建城差事的协办随承办人入籍')],
    'LAND.Posts': [X('Q-087 随专家岗作废（挂在规则兜底）')],
    'LAND.Improvements': [A('Q-112 庄园：写的是古典改良，改良保留后看要不要做'), P('减灾的改良 3 种（待灾害定）')],
    'LAND.Wonders': [A('D6 标留：10 处按区域放置；18 座按途径，删两位神后要重分')],
    'LAND.Serenity': [A('D6 标留：还读方针、灵感'), A('Q-111 民心下降：落地前的账一起看')],
    'LAND.Production': [A('需求写全由城主排；首都改成手动指派，有工部可托管')],
    'LAND.GodSpecials': [A('神的差异：用户定删两位神后，单独一个环节还要不要做')],
    'LAND.Market': [],
    'LAND.Resources': [A('Q-016、Q-017 蒸汽、众神以后')],
    # GODS
    'YOG.Faith': [C('D6 标留，但呓语、先知、族群入城都没了：新开局下旧日怎么招信徒要重写'), A('Q-138 传教转人少：指派后重看')],
    'YOG.Clamor': [X('Q-041 响动放最后设计：D2 已提前设计完'), A('D2 模型按月写，总纲按回合；默认值改回合')],
    'YOG.OuterGods': [A('Q-043、Q-044 外神流程以后；还写犹格之力')],
    'YOG.Religion': [A('D6 标留：圣训、政体还在；九位神 7 处'), A('Q-104 教派几乎全狂信：长跑看')],
    'YOG.DoctrineSites': [A('D6 标留：8 样楼和改良已进建筑清单')],
    'YOG.CivBirth': [P('灭国重建的细节（谁带头、在哪）是提议')],
    'YOG.YogStart': [X('Q-034 亚当孕育时捏人：选人卡删了'), P('亚当生的人 18 ~ 24 岁、男女轮流')],
    'YOG.Reason': [A('Q-032 上限写死 10 万：和 101 万的账一起')],
    'YOG.Gods': [D('删两位神（问题 2）：神实体、理性、神性账'), A('Q-033 莎布、奈亚本体以后')],
    'YOG.Gaze': [A('Q-132 注视严重不均：删神后再看')],
    'YOG.Oracles': [C('支柱第三条和走查「神谕要人」要暴虐的神谕和指定献人，现在的牌表达不了；用户定大后期再设计'), X('Q-058 长期背离方向：旧规则')],
    'OUTER.Pantheon': [D('删哪两位（问题 2）：我建议撒托古亚、格赫罗斯')],
    # GROWTH
    'AGENT.Appeasement': [A('Q-086 首都拿不到安抚物：星位和神谕奖励改后重看')],
    'AGENT.Sequence': [C('主教要「被注视」，注视神谕删了；用户定之后再看'), C('准神果实留空，别国升不了准神，屏障撤不了（等 AI 简化）'), X('Q-126 主角老死：主角不老'), A('Q-084、Q-049、Q-050 落地前看；每途径名额 9 → 7')],
    'AGENT.Exploration': [A('需求写由队长定；挑战神迹由玩家选编队（用户定），两条要写清楚'), A('探索归手动指派的人')],
    'BASE.Era': [A('6 位旧日、前期人少：时代推进要重算')],
    'LAND.Progress': [X('Q-118 灵感血之兄弟：灵感删了')],
    'OUTER.Skills': [A('D6 标留：自带池按九位神写了 11 处，删两位后要改')],
    'OUTER.Pathways': [D('九条 → 七条（问题 2）')],
    'AGENT.Equipment': [],
    # META
    'BASE.Shell': [A('Q-009 结局随剧情重做')],
    # NATIONS
    'LAND.Diplomacy': [X('Q-114 神的特色记关系值：特色删了'), A('Q-125 别国不打仗：人更少了；归 AI 简化')],
    'LAND.Monsters': [X('Q-113 特色要多刷怪：特色删了'), P('开局 6 国只有一两个人：宽限扩到所有文明')],
    'BASE.CityDefense': [A('D6 标留：还读方针、神谕、区域')],
    'BASE.Civilization': [A('D6 标留：文明实体上还挂政体、方针字段')],
    'BASE.Vision': [],
    # SOCIETY
    'BASE.Kin': [A('D6 标留：亚当之子 4 处；读接口跳过亚当这条要留')],
    'BASE.Bonds': [P('情欲到线也能生孩子，线占位 30'), A('Q-133 被背叛写太多：婚外生子多了更严重')],
    'LAND.Loyalty': [A('D6 标留：政体、方针、族群还在'), A('Q-077 灭国之城散伙：和灭国重建一起定')],
    'BASE.Network': [A('Q-075 对话说服：群聊工作台接')],
    'LAND.Family': [P('父亲放宽到彼此情欲到线的人'), A('排队信徒、外来者兜底删')],
    'BASE.Tastes': [A('D6 标留：亚当之子、族群各 1 处')],
    'BASE.Stances': [A('D6 标留：亚当之子、族群、旧时钟各 1 处')],
    'BASE.PersonaTags': [A('出身里的「开国始祖」「亚当亲生」「灭国遗民」是新改的，要过目')],
    # WORLD
    'LAND.MapGen': [A('投放族群 4 处：改成均衡撒 6 位始祖')],
    'LAND.Tile': [A('Q：大招搬地块工程量 D8 估')],
    'BASE.Effects': [P('新效果：减灾约 4 个'), A('去专家词 `SpecialistYield.*`')],
    'LAND.Disasters': [D('减灾手段草案（问题 4）')],
    'BASE.Errands': [A('24 种 + 新 2 种；修改良保留，不用改建造')],
    'BASE.Hex': [A('Q-002 美术尖顶')],
}
TO_CLOSE = {'Q-034', 'Q-087', 'Q-137', 'Q-069', 'Q-113', 'Q-114', 'Q-126', 'Q-118', 'Q-140', 'Q-041', 'Q-058'}
D6_OVERRIDE = {'建筑岗位': '改', '周边加成': '删', '产出': '改', '文明诞生': '重做', '城市成长与领土': '重做',
               '区域与建筑': '重做', '权重与方针表': '改', '信仰与传教': '改', '角色词条': '新'}
BONES = {
    '案': ('新建', [N('一件事的整条线：案类、主题、负责人、文书、差事、去向'), A('还没有代码；存档加版本')]),
    '文书': ('扩', [N('按案和线归；公开发言的在场名单；谁知道什么（按人）'), A('对话线号和新线号会撞（Z3 查到）')]),
    '差事': ('扩', [N('旨意单 6 栏、改旨；一道敕令多目标拆多桩；新差事运银、采买；删 Oracle、Specialist'), P('功能指派记在关系网络的职守，不算差事')]),
    '关系网络': ('扩', [N('师门、同乡、同期；朋党和机构当组织；隔代恩怨；情欲也能生孩子'), A('种类已 106 种；朋党每年一算要先估耗时')]),
    '观察层': ('扩', [N('统一的「这个人是谁」：职位、序列、性格、经历、恩怨、知道什么、手上的案')]),
    '世界事件': ('不动结构', [N('加事件：指派、托管、灭国重建'), A('别的神的神谕、神选事件要删')]),
    '指令层': ('不动结构', [N('去精力关卡；加一朝三次的关卡；加动词指派、托管、改旨')]),
    '效果与加成': ('不动结构', [N('来源加「词条」；去特色、瘟疫、专家词；加减灾')]),
    '序列表': ('不动结构', [N('去精力一列；门槛由星位的果实开放')]),
    '理性、道具与持有': ('扩', [N('个人账加神性；新道具：洗词条、稳定安抚物、四维成长；献上归定罪')]),
    '空间影响': ('不动结构', [A('33 张卡还在用格距旧数；重做时迁')]),
}
UP = N('上层设计（D0 ~ D6）',
       N('D0 定位',
         N('不能亲自动手的准神皇帝：朝堂是手段，棋局是目的'),
         N('主角：门之钥准神，不老，权能开局全有，只靠响动限制'),
         A('总设计第五节「能轻易杀死任何凡人」：D3 已定现身不能亲手杀')),
       N('D1 四条支柱',
         N('一动手，沉睡者就听见'), N('人是活的'), N('世界在发展，棋局跟着变'), N('你比所有人都活得久'),
         C('第三条写「犹格越疯神谕越暴虐」，D7-5 用户定先不考虑清醒度；到大后期设计时补')),
       N('D2 世界逻辑',
         N('十本账：人、钱粮、关系、信仰、世界发展、认知、理性、神性、响动、外神压力'),
         N('响动：共用水位，每回合回落，超线立刻苏醒，只用来限制准神'),
         N('3 位新准神进众神时代，屏障撤去'),
         A('全世界准神从 9 位变 7 位（含主角）：「7 位同时开大招就苏醒」正好踩到上限，要重算'),
         A('账表还写「让谁登神」：D3 已定本国只到天使')),
       N('D3 权力结构',
         N('两个入口：御前日、召见；例外：大招'),
         N('本国只有主角一位准神；机构能顶，王能强行；能违抗犹格'),
         A('D3 表里还是 15 阶和旧名，已被 D7-1 取代')),
       N('D4 循环',
         N('四回合一年，一年一朝；第一朝开局就开（用户定）'),
         N('一朝：敕令三次、朝会一场、召见两次；小会、批文书不限'),
         A('纸面走一朝写第 8 阶有监察：都察院是第 10 阶；一阶约 8 朝时第 41 年只到第 5 阶'),
         C('纸面结尾是神谕指定献人，现在的牌表达不了')),
       N('D5 骨架', N('新建案；扩文书、差事、关系网络、观察层')),
       N('D6 分档',
         A('这次全卡核对：约 18 张标留的卡其实要改或要清旧词，已在下面标出'),
         A('总纲「别国的王和玩家同一套」和 AI 简化要改写法')),
       N('总纲、世界观',
         A('总纲第三节「敕令」还是 10-23 版：八类、全国加成、政体给槽、星位解锁政体、主角序列提高能力'),
         A('总纲第四节「主角的城由玩家排产」「主角所在的城直接看到」；第一节心声旧写法'),
         A('世界观、主要角色：九位神的写法要跟删神改'),
         ))
D7 = N('D7 内容（十类）',
       N('1 机构：12 阶',
         N('司礼监 → 户房 → 太常寺 → 廷议 → 中书省 → 门下省 → 吏户礼兵四部 → 工部 → 刑部 → 都察院 → 锦衣卫 → 内阁'),
         N('树解锁后在首都造衙门才立；新旧交替原地改建'),
         C('写着「常任文官：日常从第 1 天就由下面办」，和手动指派要对上')),
       N('2 敕令：22 种',
         N('诏、吏、户、礼、兵、刑、工、察八门；王自己定内容才占次数'),
         N('92 条去向：敕令 58、下放 12、御批 14、入口 2、删 6'),
         N('国策开局就有（用户定要早）'),
         D('功能指派占不占次数（问题 3）')),
       N('2b 官与爵',
         N('官俸国库发，爵从封地分成，都含金币和神性；流官和封君并存；兼几个领几份'),
         A('账：官俸是国库收入的 162%，产出约 ×2，落地前算')),
       N('2c 国策：26 条',
         N('效果分散挂在具体东西上；有人得利有人恨'),
         P('各阶给几条：开局 1、廷议 2、四部 3、刑部 4、都察院 5、内阁 6'),
         A('效果还写学院、商业区、农场、军营、铁匠街、港口城，要换新楼名'),
         A('崇文、按时献祭不在表里，D7-6 却解锁它们'),
         A('谁得利谁恨：寒门、胥吏、铁匠、朝廷候选现在读不到，要改读官职、爵位、出身词条')),
       N('3 事由与案',
         N('14 案类；题和奏两条路；诉求八种；不理也是一种选择'),
         A('事由「收留」的对象只剩灭国的人')),
       N('4 差事',
         N('旨意单 6 栏；拨款变运银；奖励和工钱不再凭空'),
         N('24 种 + 运银、采买')),
       N('5 神谕',
         N('牌只在御前日开始时抽；随机，只发办得到的'),
         N('做了对得上的事自动消卡，发奖励；到期反噬，不杀主角'),
         N('神谕是犹格影响世界的意志（世界观已改）')),
       N('6 星位：63 颗',
         N('科技、文化两条树干；15 根果实树枝结出信徒到天使；24 根树叶'),
         N('王必须选，御前日里选；神性、信仰不进树'),
         A('解锁列旧名：圣堂区、商业区、使节区、铁匠街、学院、诗人广场、港口、医院、议政厅树枝'),
         A('一阶约 8 朝没进模型')),
       N('7 角色词条',
         N('12 岁抽出身 1 + 随机 2；后天 37 条'),
         C('主教的「被注视」用户定之后再看，但司祭升主教可能卡住')),
       N('8 灾害',
         N('洪水、旱灾、火山、地震、火灾；小大两档；只死凡人；有过后的加成'),
         D('减灾手段草案（问题 4）'),
         A('还写改良、区域、农场、牧场')),
       N('9 建筑',
         N('没有区域、相邻；一栋一格；改良算地块产出，建筑可以上多人'),
         N('主城建筑分城不能建：王座、衙门（具体哪几栋是提议）'),
         P('楼占了格不出地形产出')),
       N('10 开局',
         N('主角坐城，第一朝开局就开；亚当诞下 6 位始祖建城；按粮食生无信仰的人；第一个孩子后停'),
         N('没有夫妻也能生：放宽到彼此情欲到线'),
         N('灭国：幸存者重建；都死了亚当生新始祖'),
         D('第一朝城里只有主角，任命谁（问题 1）'),
         P('亚当生的人 18 ~ 24 岁、男女轮流；开局宽限扩到所有文明')),
       N('神的差异',
         N('用户定删两位，加犹格共 7 位'),
         D('删哪两位（问题 2）'),
         A('其余差异还要不要单独设计，等你梳理')),
       N('88 项总表', N('用户定梳理完再说')))
QUESTIONS = N('要你定的 4 问',
              D('问题 1 第一朝城里只有主角，任命谁：甲 亚当第一回合先给主角城生一人；乙 第一朝不任命，第二朝再任'),
              D('问题 2 删哪两位：甲 撒托古亚、格赫罗斯；乙 你另选'),
              D('问题 3 指派功能占不占敕令次数：甲 占一次，一直有效到换人；乙 不占'),
              D('问题 4 减灾草案：堤坝、水渠、护林所、地动仪、观象台，加粮仓；甲 按这个；乙 你改'))
ACCOUNTS = N('落地前要算的账',
             N('第一个孩子哪年出生：约第 2 ~ 4 年，世界 36 ~ 64 人（长跑验）'),
             N('前期人少：约 300 人 → 第 2 年约 36 人；时代、官职、战争都变'),
             N('时钟 12 → 4 回合一年'), N('金币、神性产出约 ×2；官俸'),
             N('工钱：专家工钱没了，市民工钱改城库，差事奖励没了'),
             N('星位节奏：神性不再推研究'), N('理性：中位 700 约 101 万；删神后流向'),
             N('响动：准神上限 7'), N('首都格子：衙门约 9 格，一环只有 6 格'),
             N('一年三次敕令世界还转不转'), N('基线只重记一次（C0-21）'))
SCALE = N('代码规模（grep 粗数）',
          N('区域：约 75 个源文件'), N('专家：43 个文件 261 处'), N('政体：22 个文件 129 处'),
          N('营地、入城队列、收留：18 个文件 81 处'), N('时钟：64 处'), N('改良：54 个文件，用户定保留后改动小很多'),
          N('大招搬地块：全游戏最难之一，D8 单独估'), N('建议区域、专家一起拆'))
UI = N('界面（36，D6；统一重做在最后）',
       N('留（14）', N('主菜单、设置、存档页、读档页、开局向导、选首都、工坊、角色工坊、界面风格、网页界面层、地图叠加层、透镜、日志面板、布告')),
       N('改（16）',
         N('集市、人物面板、城市面板、顶栏、局内界面、通知栏、召见对话框、政令面板、献祭与神谕面板、外交面板、失败画面、出手顺序条、讨价还价卡、碎瓶结算、剧情界面'),
         N('星位图：平时只读，御前日里选'),
         A('城市面板：专家岗改工作位；区域没了')),
       N('删（6）', N('亚当之子选人卡、打造弹窗、晋升弹窗、闯关弹窗、谈判桌、城破处置')),
       N('新', N('御前日（内侍呈册、朝会群聊、小会、确认页）、案册、旨意单')),
       A('D6 没算：功能指派、托管的入口放哪'))


def read_cards():
    cards = []
    for f in sorted(CARDS.rglob('*.md')):
        if f.name.startswith('_') or f.name == 'README.md':
            continue
        text = f.read_text(encoding='utf-8')
        m = re.match(r'---\n(.*?)\n---\n', text, re.S)
        if not m:
            continue
        head = m.group(1)

        def g(k):
            x = re.search(rf'^{k}:\s*(.*)$', head, re.M)
            return x.group(1).strip() if x else ''
        if not g('id'):
            continue
        body = text[m.end():]
        secs = re.split(r'^## ', body, flags=re.M)
        sec = {s.split('\n', 1)[0].strip(): (s.split('\n', 1)[1] if '\n' in s else '') for s in secs[1:]}
        nd = ''.join(v for k, v in sec.items() if k.startswith('新设计'))
        p = re.search(r'(?:### 2\.0[^\n]*\n+|\*\*2\.0[^\n]*?\*\*)(.+?)(?:\n\n|\Z)', nd, re.S)
        need = clean(p.group(1)) if p else ''
        queue = re.findall(r'^- (Q-\d+) · ([^\n]*)', sec.get('挂起', ''), re.M)
        bones = re.findall(r'^\s+-\s+BONE\.(\w+):\s*(\S+)', head, re.M)
        cards.append(dict(id=g('id'), name=g('name'), line=g('line'), status=g('status'), refactor=g('refactor'),
                          need=need, queue=queue, bones=bones, backbone=f.parent.name == '0-Backbone'))
    return cards


def clean(s):
    s = re.sub(r'\[([^\]]+)\]\([^)]*\)', r'\1', s.replace('\n', ' '))
    s = s.replace('**', '').replace('`', '')
    s = re.sub(r'这段是需求.*$', '', s)
    s = re.sub(r'代码 D8 才动.*$', '', s)
    return s.strip(' 。') + ('。' if s.strip() else '')


def d6_grades():
    t = (PLANS / '虚无之前2.0-D6-结构.md').read_text(encoding='utf-8')
    grade = {}
    for line in t.split('## 二、重做')[1].split('## 三、改')[0].splitlines():
        m = re.match(r'\| ([^|]+) \| [^|]+ \| ', line)
        if m and m.group(1) not in ('卡', '---'):
            grade[m.group(1).strip()] = '重做'
    for line in t.split('## 三、改')[1].split('## 四、留')[0].splitlines():
        m = re.match(r'\| [A-Z]+ \| ([^|]+) \| ', line)
        if m:
            grade[m.group(1).strip()] = '改'
    for line in t.split('## 四、留')[1].split('**删：**')[0].splitlines():
        m = re.match(r'\| [A-Z]+（\d+） \| ([^|]+) \|', line)
        if m:
            for name in m.group(1).split('、'):
                grade[name.strip()] = '留'
    grade['神的特色'] = '删'
    grade.update(D6_OVERRIDE)
    return grade


def split_long(text, limit=46):
    """Mind-map nodes read badly when long: break at Chinese clause marks."""
    parts, cur = [], ''
    for piece in re.split(r'(?<=[；。])', text):
        if cur and len(cur) + len(piece) > limit:
            parts.append(cur)
            cur = ''
        cur += piece
    if cur:
        parts.append(cur)
    return [p.strip('；。 ') for p in parts if p.strip('；。 ')]


def card_node(c, grade):
    g = grade.get(c['name'])
    kids = [N(p) for p in split_long(c['need'])] if c['need'] else ([N('规则不变') if g == '留' else None])
    kids += OVERLAY.get(c['id'], [])
    shown = {m for n in OVERLAY.get(c['id'], []) for m in re.findall(r'Q-\d+', n['t'])}
    for q, text in c['queue']:
        if q in shown:
            continue
        short = clean(text)
        short = short[:44] + '…' if len(short) > 44 else short.rstrip('。')
        kids.append(X(f'{q} {short}') if q in TO_CLOSE else N(f'挂起 {q} {short}'))
    if c['bones']:
        kids.append(N('读写骨架：' + '、'.join(f'{b}（{m}）' for b, m in c['bones'])))
    title = f"{c['name']} · {g or '？'}"
    node = N(title, *kids)
    if g is None:
        node['c'].insert(0, A('D6 分档里没有这张卡'))
    return node


LINES = [('COURT', '朝廷'), ('STORY', '剧情与记录'), ('ECON', '经济与城建'), ('GROWTH', '成长'), ('SOCIETY', '社会'),
         ('NATIONS', '国家'), ('GODS', '神'), ('DRIVE', '驱动'), ('WORLD', '世界基础'), ('META', '外壳')]


def tag_counts(node):
    counts = {}
    if node['tag']:
        counts[node['tag']] = 1
    for c in node['c']:
        for t, n in tag_counts(c).items():
            counts[t] = counts.get(t, 0) + n
    return counts


def collect(node, path, out):
    if node['tag']:
        out.setdefault(node['tag'], []).append((path, node['t']))
    for c in node['c']:
        collect(c, path + [strip_summary(node['t'])], out)


def strip_summary(t):
    return re.sub(r'（(冲突|待定|待对齐|提议|待关)[^）]*）$', '', t)


def annotate(node, top=True):
    """Roll tag counts up into titles so a collapsed branch still shows what is inside."""
    for c in node['c']:
        annotate(c, False)
    if top or not node['c']:
        return
    counts = tag_counts(node)
    own = node['tag']
    if own:
        counts[own] -= 1
    counts = {t: n for t, n in counts.items() if n}
    if counts:
        order = sorted(counts, key=TAG_RANK.get)
        node['t'] += '（' + ' '.join(f'{t}{counts[t]}' for t in order) + '）'
        if not own:
            node['roll'] = order[0]


def build():
    cards = read_cards()
    grade = d6_grades()
    bones = N('骨架（11）')
    backbone_cards = {c['name']: c for c in cards if c['backbone']}
    for name, (kind, kids) in BONES.items():
        c = backbone_cards.get(name)
        bones['c'].append(N(f"{name} · {kind}" + (f"（现状：{c['status']}）" if c else ''), *kids))
    systems = N('系统卡')
    total = 0
    for line, label in LINES:
        members = [c for c in cards if c['line'] == line and not c['backbone']]
        total += len(members)
        systems['c'].append(N(f'{line} {label}（{len(members)} 张）', *[card_node(c, grade) for c in members]))
    systems['t'] = f'系统卡（{total} 张）'
    legend = N('图例',
               C('有冲突：定了的东西互相打架'), D('待定：等你选'), A('待对齐：方向定了，文字、卡头或代码没跟上'),
               P('提议：我提的，你还没确认'), X('待关：挂起可以作废'),
               N('卡名后面的留、改、重做、删、新是这张卡在 2.0 的分档'),
               N('括号里的数是这一支下面各种标记的条数'),
               N('核对方式：全部卡的卡头、2.0 需求、挂起和已删概念的命中都过了；规则正文没有逐句读'))
    root = N('虚无之前 2.0 重构（到 2026-11-07）', legend, QUESTIONS, UP, bones, systems, D7, UI, ACCOUNTS, SCALE)
    summary_src = N('', QUESTIONS and UP, bones, systems, D7, UI)
    bag = {}
    collect(summary_src, [], bag)
    summary = N('按标记汇总（只看要处理的）')
    for tag in TAGS:
        items = bag.get(tag, [])
        if tag == '提议' or tag == '待关' or tag == '待对齐' or tag == '冲突' or tag == '待定':
            summary['c'].append(N(f'{tag}（{len(items)}）', *[N(p[-1] + '：' + t if p else t, tag=tag) for p, t in items]))
    root['c'].insert(2, summary)
    for c in root['c']:
        if c is not legend and c is not summary:
            annotate(c)
    return root, bag, total, grade, cards


def label(n):
    return f"【{n['tag']}】{n['t']}" if n['tag'] else n['t']


def marker(n):
    return n['tag'] or n.get('roll')


def to_mm(root):
    def walk(n, depth):
        tag = marker(n)
        attrs = f'TEXT={quoteattr(label(n))}'
        if tag:
            attrs += f' COLOR="{TAGS[tag][2]}"'
        if depth >= 2 and n['c']:
            attrs += ' FOLDED="true"'
        inner = ''
        if tag:
            inner += f'<icon BUILTIN="{TAGS[tag][1]}"/>'
        inner += ''.join(walk(c, depth + 1) for c in n['c'])
        return f'<node {attrs}>{inner}</node>\n'
    return '<map version="1.0.1">\n' + walk(root, 0) + '</map>\n'


def new_id():
    return uuid.uuid4().hex[:26]


def to_zen(n, depth=0):
    tag = marker(n)
    d = {'id': new_id(), 'title': label(n)}
    if tag:
        d['markers'] = [{'markerId': TAGS[tag][0]}]
    if n['c']:
        d['children'] = {'attached': [to_zen(c, depth + 1) for c in n['c']]}
        if depth >= 2:
            d['branch'] = 'folded'
    return d


def to_xml8(n, depth=0, root=False):
    tag = marker(n)
    b = ' branch="folded"' if depth >= 2 and n['c'] else ''
    cls = ' structure-class="org.xmind.ui.map.unbalanced"' if root else ''
    s = f'<topic id="{new_id()}"{cls}{b}><title>{escape(label(n))}</title>'
    if tag:
        s += f'<marker-refs><marker-ref marker-id="{TAGS[tag][0]}"/></marker-refs>'
    if n['c']:
        s += '<children><topics type="attached">' + ''.join(to_xml8(c, depth + 1) for c in n['c']) + '</topics></children>'
    return s + '</topic>'


def write_xmind(root, path):
    zen = [{'id': new_id(), 'class': 'sheet', 'title': '重构', 'rootTopic': {**to_zen(root), 'class': 'topic', 'structureClass': 'org.xmind.ui.map.unbalanced'}}]
    xml8 = ('<?xml version="1.0" encoding="UTF-8" standalone="no"?>'
            '<xmap-content xmlns="urn:xmind:xmap:xmlns:content:2.0" xmlns:fo="http://www.w3.org/1999/XSL/Format" '
            'xmlns:svg="http://www.w3.org/2000/svg" xmlns:xhtml="http://www.w3.org/1999/xhtml" '
            'xmlns:xlink="http://www.w3.org/1999/xlink" version="2.0">'
            f'<sheet id="{new_id()}">' + to_xml8(root, root=True) + '<title>重构</title></sheet></xmap-content>')
    manifest8 = ('<?xml version="1.0" encoding="UTF-8" standalone="no"?>'
                 '<manifest xmlns="urn:xmind:xmap:xmlns:manifest:1.0">'
                 '<file-entry full-path="content.xml" media-type="text/xml"/>'
                 '<file-entry full-path="meta.xml" media-type="text/xml"/>'
                 '<file-entry full-path="META-INF/" media-type=""/>'
                 '<file-entry full-path="META-INF/manifest.xml" media-type="text/xml"/></manifest>')
    meta8 = ('<?xml version="1.0" encoding="UTF-8" standalone="no"?>'
             '<meta xmlns="urn:xmind:xmap:xmlns:meta:2.0" version="2.0"/>')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('content.json', json.dumps(zen, ensure_ascii=False))
        z.writestr('metadata.json', json.dumps({'creator': {'name': 'XW', 'version': '1'}}))
        z.writestr('manifest.json', json.dumps({'file-entries': {'content.json': {}, 'metadata.json': {}}}))
        z.writestr('content.xml', xml8)
        z.writestr('meta.xml', meta8)
        z.writestr('META-INF/manifest.xml', manifest8)


def to_md(n, depth=0):
    head = '#' * (depth + 1) + ' ' if depth < 3 else '  ' * (depth - 3) + '- '
    return head + label(n) + '\n' + ''.join(to_md(c, depth + 1) for c in n['c'])


def main():
    root, bag, total, grade, cards = build()
    OUT.mkdir(exist_ok=True)
    (OUT / f'{STEM}.mm').write_bytes(to_mm(root).encode('utf-8'))
    write_xmind(root, OUT / f'{STEM}.xmind')
    (OUT / f'{STEM}.md').write_bytes(to_md(root).encode('utf-8'))

    # checks
    ET.parse(OUT / f'{STEM}.mm')
    with zipfile.ZipFile(OUT / f'{STEM}.xmind') as z:
        zen = json.loads(z.read('content.json'))
        ET.fromstring(z.read('content.xml'))
        ET.fromstring(z.read('META-INF/manifest.xml'))

    def count(t):
        return 1 + sum(count(c) for c in t.get('children', {}).get('attached', []))
    names = {c['name'] for c in cards if not c['backbone']}
    print('system cards', total, 'nodes', count(zen[0]['rootTopic']))
    print('tags', {t: len(v) for t, v in bag.items()})
    print('no grade', sorted(n for n in names if n not in grade))
    print('grade without card', sorted(n for n in grade if n not in names))
    ids = {c['id'] for c in cards}
    print('overlay ids missing', sorted(i for i in OVERLAY if i not in ids))
    print('backbones missing', sorted(n for n in BONES if n not in {c['name'] for c in cards if c['backbone']}))


if __name__ == '__main__':
    main()
