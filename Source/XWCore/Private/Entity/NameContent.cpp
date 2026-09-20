// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/NameTable.h"

/**
 * ⭐ 名字内容表 —— 各神话中的**凡人**（英雄、王、匠人、先知、旅人）。
 *
 * ⚠️ 挑选原则：
 *   1. **不用神名** —— 神在本作是一等实体，另有名字。
 *   2. 半神也不用 —— ⭐ 序列体系里"半神"是有含义的。
 *   3. 优先取有名有姓、读得顺的中文译名。
 *   4. ⚠️⚠️ **绝不能出现「亚当」「夏娃」** —— 亚当是天使之王，
 *      ⭐⭐ 名字池里再出一个亚当，画面上会有两个亚当，
 *      而那看着像实体系统重复生成，查不到内容表这边来。
 *      生成脚本里有一条断言挡着。
 *
 * ⭐ 共 **533** 个，来自 23 组神话（2026-09-20 由约 144 个扩充而来）。
 *   ⚠️ 扩充的直接原因：批量生成 300 个角色时，130 个名字必然大量重复。
 *
 * ⚠️ 重名**仍然可能**（500 个名字、一局几百人）—— 那条挂在重构日志 H-23，
 *   ⭐ 真正的解法是加姓氏 / 不重复发牌，不是继续堆名字。
 *
 * ⏳ 这张表**将来要外置成 JSON**（`Data/Names/`，方案已定未做，H-13）——
 *    ⭐ 届时这里的函数签名不变，只是查的表换了。
 */

namespace XWNames
{

const TArray<FString>& GetAll()
{
	static const TArray<FString> Names = []()
	{
		TArray<FString> Out;
		Out.Reserve(533);

		auto Add = [&Out](std::initializer_list<const TCHAR*> List)
		{
			for (const TCHAR* Each : List) { Out.Add(FString(Each)); }
		};

		// --- 希腊（56）---
		Add({ TEXT("俄狄浦斯"), TEXT("伊阿宋"), TEXT("珀尔修斯"), TEXT("赫克托耳"),
			  TEXT("俄瑞斯忒斯"), TEXT("墨涅拉俄斯"), TEXT("阿伽门农"), TEXT("代达罗斯"),
			  TEXT("忒修斯"), TEXT("安提戈涅"), TEXT("卡珊德拉"), TEXT("珀涅罗珀"),
			  TEXT("阿塔兰忒"), TEXT("伊菲革涅亚"), TEXT("阿尔刻提斯"), TEXT("菲罗克忒忒斯"),
			  TEXT("涅斯托耳"), TEXT("狄俄墨得斯"), TEXT("普里阿摩斯"), TEXT("赫卡柏"),
			  TEXT("奥德修斯"), TEXT("埃阿斯"), TEXT("帕特罗克洛斯"), TEXT("伊多墨纽斯"),
			  TEXT("菲罗墨拉"), TEXT("普罗克涅"), TEXT("尼俄柏"), TEXT("坦塔罗斯"),
			  TEXT("西西弗斯"), TEXT("伊克西翁"), TEXT("阿德墨托斯"), TEXT("墨勒阿革洛斯"),
			  TEXT("欧律狄刻"), TEXT("皮格马利翁"), TEXT("加拉忒亚"), TEXT("赫洛"),
			  TEXT("利安德"), TEXT("阿德剌斯托斯"), TEXT("安菲阿剌俄斯"), TEXT("埃特俄克勒斯"),
			  TEXT("波吕尼刻斯"), TEXT("伊斯墨涅"), TEXT("克瑞翁"), TEXT("伊俄卡斯忒"),
			  TEXT("拉伊俄斯"), TEXT("提瑞西阿斯"), TEXT("皮拉得斯"), TEXT("厄勒克特拉"),
			  TEXT("克吕泰涅斯特拉"), TEXT("布里塞伊斯"), TEXT("阿尔喀诺俄斯"), TEXT("瑙西卡"),
			  TEXT("忒勒马科斯"), TEXT("欧迈俄斯"), TEXT("拉俄达墨亚"), TEXT("普罗忒西拉俄斯") });

		// --- 罗马（20）---
		Add({ TEXT("埃涅阿斯"), TEXT("图尔努斯"), TEXT("拉维尼娅"), TEXT("拉丁努斯"),
			  TEXT("阿斯卡尼乌斯"), TEXT("帕拉斯"), TEXT("卡米拉"), TEXT("尼苏斯"),
			  TEXT("欧律阿罗斯"), TEXT("埃万德尔"), TEXT("卢克蕾提娅"), TEXT("布鲁图斯"),
			  TEXT("贺拉提乌斯"), TEXT("穆奇乌斯"), TEXT("克洛莉亚"), TEXT("努玛"),
			  TEXT("塔克文"), TEXT("维吉尼亚"), TEXT("科里奥兰努斯"), TEXT("雷古卢斯") });

		// --- 北欧 / 日耳曼（40）---
		Add({ TEXT("西格德"), TEXT("贡纳尔"), TEXT("布伦希尔德"), TEXT("古德露恩"),
			  TEXT("哈根"), TEXT("雷金"), TEXT("沃尔松"), TEXT("西格妮"),
			  TEXT("斯塔卡德"), TEXT("赫尔吉"), TEXT("斯瓦瓦"), TEXT("霍格尼"),
			  TEXT("埃吉尔"), TEXT("英格"), TEXT("弗罗蒂"), TEXT("赫尔沃"),
			  TEXT("辛菲奥特利"), TEXT("博尔吉尔德"), TEXT("斯瓦尼希尔德"), TEXT("约慕恩雷克"),
			  TEXT("阿特利"), TEXT("古托姆"), TEXT("阿斯拉格"), TEXT("兰德维尔"),
			  TEXT("沃尔隆德"), TEXT("格雷蒂尔"), TEXT("贡劳格"), TEXT("赫尔加"),
			  TEXT("托尔斯泰因"), TEXT("英吉比约格"), TEXT("斯诺里"), TEXT("哈尔夫丹"),
			  TEXT("伊瓦尔"), TEXT("西格蒙德"), TEXT("希约迪丝"), TEXT("赫罗尔夫"),
			  TEXT("拉格纳"), TEXT("奥托"), TEXT("哈达尔"), TEXT("霍德布罗德") });

		// --- 美索不达米亚（20）---
		Add({ TEXT("吉尔伽美什"), TEXT("恩奇都"), TEXT("乌特纳皮什提姆"), TEXT("阿达帕"),
			  TEXT("埃塔纳"), TEXT("卢伽尔班达"), TEXT("阿特拉哈西斯"), TEXT("西杜丽"),
			  TEXT("恩美卡尔"), TEXT("乌尔沙纳比"), TEXT("萨尔贡"), TEXT("纳拉姆辛"),
			  TEXT("恩赫杜安娜"), TEXT("舒尔吉"), TEXT("齐乌苏德拉"), TEXT("恩基美杜"),
			  TEXT("乌尔南谢"), TEXT("库巴巴"), TEXT("阿伽"), TEXT("比尔伽美斯") });

		// --- 凯尔特 · 爱尔兰（24）---
		Add({ TEXT("库丘林"), TEXT("芬恩"), TEXT("迪尔姆德"), TEXT("格兰妮"),
			  TEXT("德尔德丽"), TEXT("奥辛"), TEXT("康莱"), TEXT("艾默"),
			  TEXT("梅芙"), TEXT("弗格斯"), TEXT("康纳尔"), TEXT("奥斯卡"),
			  TEXT("布兰"), TEXT("马赫"), TEXT("艾斯林"), TEXT("凯尔特查"),
			  TEXT("纳西"), TEXT("弗迪亚"), TEXT("洛加雷"), TEXT("凯特"),
			  TEXT("埃泰恩"), TEXT("艾尔默"), TEXT("埃奥哈德"), TEXT("艾德") });

		// --- 凯尔特 · 威尔士（马比诺吉昂）（16）---
		Add({ TEXT("普伊尔"), TEXT("里安农"), TEXT("普里德利"), TEXT("布兰温"),
			  TEXT("马纳威丹"), TEXT("埃夫尼西恩"), TEXT("马斯"), TEXT("格威迪恩"),
			  TEXT("里尤"), TEXT("布洛黛维"), TEXT("库尔威奇"), TEXT("奥尔温"),
			  TEXT("伊斯巴达登"), TEXT("格罗努"), TEXT("阿里安赫罗德"), TEXT("基尔希") });

		// --- 芬兰 · 波罗的（卡勒瓦拉）（16）---
		Add({ TEXT("维纳莫宁"), TEXT("伊尔马利宁"), TEXT("莱明凯宁"), TEXT("库勒沃"),
			  TEXT("艾诺"), TEXT("约卡海宁"), TEXT("马尔亚塔"), TEXT("温塔莫"),
			  TEXT("洛希"), TEXT("阿赫蒂"), TEXT("蒂耶拉"), TEXT("库利克"),
			  TEXT("安妮基"), TEXT("奥斯莫塔尔"), TEXT("苏奥梅塔尔"), TEXT("维普宁") });

		// --- 印度（38）---
		Add({ TEXT("阿周那"), TEXT("毗湿摩"), TEXT("迦尔纳"), TEXT("坚战"),
			  TEXT("怖军"), TEXT("德罗纳"), TEXT("难敌"), TEXT("黑公主"),
			  TEXT("贡蒂"), TEXT("无种"), TEXT("偕天"), TEXT("阿湿波陀摩"),
			  TEXT("罗摩"), TEXT("悉多"), TEXT("罗什曼那"), TEXT("波哩提毗"),
			  TEXT("那罗"), TEXT("达摩衍蒂"), TEXT("沙恭达罗"), TEXT("豆扇陀"),
			  TEXT("婆罗多"), TEXT("哈利什昌德拉"), TEXT("特里香古"), TEXT("毗奢密多罗"),
			  TEXT("极裕仙人"), TEXT("广博仙人"), TEXT("投山仙人"), TEXT("维毗沙那"),
			  TEXT("曼陀罗"), TEXT("沙特鲁格纳"), TEXT("优哩婆湿"), TEXT("补卢罗婆娑"),
			  TEXT("耶雅提"), TEXT("提婆衍尼"), TEXT("舍弥湿达"), TEXT("普鲁"),
			  TEXT("迦度"), TEXT("苏羯哩婆") });

		// --- 波斯（30）---
		Add({ TEXT("鲁斯塔姆"), TEXT("索赫拉布"), TEXT("扎尔"), TEXT("西亚沃什"),
			  TEXT("卡维"), TEXT("法里东"), TEXT("贾姆希德"), TEXT("图斯"),
			  TEXT("戈尔达法里德"), TEXT("比赞"), TEXT("伊拉治"), TEXT("萨尔姆"),
			  TEXT("图尔"), TEXT("曼努切赫尔"), TEXT("诺扎尔"), TEXT("扎哈克"),
			  TEXT("卡乌斯"), TEXT("霍斯鲁"), TEXT("古达尔兹"), TEXT("吉夫"),
			  TEXT("马尼杰"), TEXT("阿夫拉西亚卜"), TEXT("皮兰"), TEXT("埃斯凡迪亚尔"),
			  TEXT("戈什塔斯普"), TEXT("巴赫拉姆"), TEXT("希林"), TEXT("法尔哈德"),
			  TEXT("扎里尔"), TEXT("塔赫米娜") });

		// --- 斯拉夫（20）---
		Add({ TEXT("伊利亚"), TEXT("多布雷尼亚"), TEXT("阿廖沙"), TEXT("斯维亚托戈尔"),
			  TEXT("沃尔加"), TEXT("米库拉"), TEXT("萨德科"), TEXT("瓦西丽莎"),
			  TEXT("丹尼洛"), TEXT("马琳娜"), TEXT("伊万"), TEXT("瓦西里"),
			  TEXT("柳博莎"), TEXT("米哈伊洛"), TEXT("斯塔夫尔"), TEXT("波塔克"),
			  TEXT("涅夫拉"), TEXT("杜纳伊"), TEXT("赫滕"), TEXT("斯图潘") });

		// --- 日本（24）---
		Add({ TEXT("日本武尊"), TEXT("俵藤太"), TEXT("坂田金时"), TEXT("渡边纲"),
			  TEXT("卜部季武"), TEXT("碓井贞光"), TEXT("弟橘媛"), TEXT("竹取翁"),
			  TEXT("浦岛"), TEXT("八百比丘尼"), TEXT("源赖光"), TEXT("源义经"),
			  TEXT("武藏坊弁庆"), TEXT("那须与一"), TEXT("巴御前"), TEXT("静御前"),
			  TEXT("安倍晴明"), TEXT("菅原道真"), TEXT("小野小町"), TEXT("在原业平"),
			  TEXT("辉夜姬"), TEXT("乙姬"), TEXT("桃太郎"), TEXT("一寸法师") });

		// --- 朝鲜（12）---
		Add({ TEXT("朱蒙"), TEXT("温祚"), TEXT("沸流"), TEXT("柳花"),
			  TEXT("金蛙"), TEXT("昔脱解"), TEXT("金阏智"), TEXT("朴赫居世"),
			  TEXT("乙支文德"), TEXT("阏英"), TEXT("好童"), TEXT("于氏") });

		// --- 中国（35）---
		Add({ TEXT("后羿"), TEXT("夸父"), TEXT("精卫"), TEXT("刑天"),
			  TEXT("嫘祖"), TEXT("仓颉"), TEXT("伯益"), TEXT("务成"),
			  TEXT("鲧"), TEXT("常仪"), TEXT("彭祖"), TEXT("伶伦"),
			  TEXT("大禹"), TEXT("舜"), TEXT("尧"), TEXT("皋陶"),
			  TEXT("后稷"), TEXT("契"), TEXT("伯夷"), TEXT("叔齐"),
			  TEXT("伍子胥"), TEXT("干将"), TEXT("莫邪"), TEXT("鲁班"),
			  TEXT("扁鹊"), TEXT("杜康"), TEXT("宁封子"), TEXT("巫咸"),
			  TEXT("竖亥"), TEXT("太章"), TEXT("王亥"), TEXT("敬姜"),
			  TEXT("荆轲"), TEXT("聂政"), TEXT("弄玉") });

		// --- 埃及（20）---
		Add({ TEXT("辛努亥"), TEXT("伊姆霍特普"), TEXT("拉美西"), TEXT("涅菲尔"),
			  TEXT("安虎尔"), TEXT("巴塔"), TEXT("阿努普"), TEXT("塔耶特"),
			  TEXT("德迪"), TEXT("斯涅弗鲁"), TEXT("胡夫"), TEXT("哈杰德夫"),
			  TEXT("拉乌塞尔"), TEXT("鲁德杰德特"), TEXT("阿赫托伊"), TEXT("涅费尔提"),
			  TEXT("伊普味"), TEXT("塔蒂"), TEXT("森穆特"), TEXT("韦斯特卡") });

		// --- 希伯来 · 近东（20）---
		Add({ TEXT("该隐"), TEXT("亚伯"), TEXT("塞特"), TEXT("以诺"),
			  TEXT("玛土撒拉"), TEXT("挪亚"), TEXT("闪"), TEXT("含"),
			  TEXT("雅弗"), TEXT("宁录"), TEXT("亚伯拉罕"), TEXT("以撒"),
			  TEXT("雅各"), TEXT("约瑟"), TEXT("摩西"), TEXT("约书亚"),
			  TEXT("参孙"), TEXT("大利拉"), TEXT("底波拉"), TEXT("基甸") });

		// --- 阿拉伯（20）---
		Add({ TEXT("安塔拉"), TEXT("阿卜拉"), TEXT("伊姆鲁"), TEXT("哈提姆"),
			  TEXT("赛义夫"), TEXT("玛吉农"), TEXT("蕾拉"), TEXT("辛巴达"),
			  TEXT("阿拉丁"), TEXT("莫尔加娜"), TEXT("舍赫拉查德"), TEXT("敦亚扎德"),
			  TEXT("舒赫鲁曼"), TEXT("哈桑"), TEXT("卡马尔"), TEXT("布杜尔"),
			  TEXT("阿布·纳瓦斯"), TEXT("祖拜达"), TEXT("祖·亚赞"), TEXT("安塔尔") });

		// --- 亚美尼亚 · 高加索（15）---
		Add({ TEXT("阿拉姆"), TEXT("海克"), TEXT("阿尔塔瓦兹德"), TEXT("索斯兰"),
			  TEXT("巴特拉兹"), TEXT("萨塔娜"), TEXT("乌里兹马格"), TEXT("阿姆兰"),
			  TEXT("阿米兰"), TEXT("塔里埃尔"), TEXT("阿夫坦迪尔"), TEXT("涅斯坦"),
			  TEXT("希亚瓦尔什"), TEXT("阿尔迪尼"), TEXT("舍尔盖") });

		// --- 突厥 · 蒙古（15）---
		Add({ TEXT("乌古斯"), TEXT("阔尔库特"), TEXT("阿勒帕米什"), TEXT("玛纳斯"),
			  TEXT("塞麦台"), TEXT("库鲁曼别克"), TEXT("江格尔"), TEXT("洪古尔"),
			  TEXT("阿拉坦策吉"), TEXT("孛儿帖·赤那"), TEXT("阿阑豁阿"), TEXT("孛端察儿"),
			  TEXT("合不勒"), TEXT("也速该"), TEXT("诃额仑") });

		// --- 不列颠 · 亚瑟王传奇（25）---
		Add({ TEXT("亚瑟"), TEXT("兰斯洛特"), TEXT("高文"), TEXT("珀西瓦尔"),
			  TEXT("加拉哈德"), TEXT("特里斯坦"), TEXT("伊索尔德"), TEXT("桂妮薇儿"),
			  TEXT("凯"), TEXT("贝德维尔"), TEXT("莫德雷德"), TEXT("摩根"),
			  TEXT("乌瑟"), TEXT("伊格赖因"), TEXT("加雷斯"), TEXT("加赫里斯"),
			  TEXT("阿格规文"), TEXT("帕洛米迪斯"), TEXT("鲍斯"), TEXT("莱昂内尔"),
			  TEXT("埃克托"), TEXT("伊莱恩"), TEXT("尼缪埃"), TEXT("马克"),
			  TEXT("梅林") });

		// --- 东南亚（12）---
		Add({ TEXT("潘吉"), TEXT("詹达尔"), TEXT("达玛尔武兰"), TEXT("肯·阿洛克"),
			  TEXT("肯·德德斯"), TEXT("加查·马达"), TEXT("玛琳·孔达"), TEXT("马朗·库斯瓦"),
			  TEXT("松·彭"), TEXT("涛·洪"), TEXT("昂·唐"), TEXT("銮·帕萨特") });

		// --- 中南美洲（20）---
		Add({ TEXT("乌纳普"), TEXT("斯巴兰克"), TEXT("伊希基克"), TEXT("伊希姆卡内"),
			  TEXT("巴拉姆·基切"), TEXT("巴拉姆·阿卡布"), TEXT("玛胡库塔"), TEXT("伊基·巴拉姆"),
			  TEXT("内萨瓦尔科约特尔"), TEXT("莫克特苏马"), TEXT("库奥赫特莫克"), TEXT("马利纳尔"),
			  TEXT("帕查库特克"), TEXT("曼科"), TEXT("玛玛·奥克略"), TEXT("阿塔瓦尔帕"),
			  TEXT("瓦斯卡尔"), TEXT("图帕克"), TEXT("奥扬泰"), TEXT("库西") });

		// --- 非洲（20）---
		Add({ TEXT("松迪亚塔"), TEXT("苏马奥罗"), TEXT("巴拉·法塞凯"), TEXT("索戈隆"),
			  TEXT("姆万迪"), TEXT("利安加"), TEXT("希卡"), TEXT("恩戈洛"),
			  TEXT("奇卡"), TEXT("卡格韦"), TEXT("基恩图"), TEXT("恩坎比"),
			  TEXT("莫雷米"), TEXT("沙卡"), TEXT("姆巴"), TEXT("乌尼翁加"),
			  TEXT("库姆巴"), TEXT("塞内"), TEXT("法拉"), TEXT("迪亚拉") });

		// --- 波利尼西亚 · 大洋洲（15）---
		Add({ TEXT("塔法基"), TEXT("卡雷"), TEXT("希娜"), TEXT("鲁佩"),
			  TEXT("提尼拉乌"), TEXT("拉塔"), TEXT("阿皮库拉"), TEXT("卡哈伊"),
			  TEXT("瓦希埃罗阿"), TEXT("库佩"), TEXT("托伊"), TEXT("法卡塔乌"),
			  TEXT("帕伊凯亚"), TEXT("马纳伊亚"), TEXT("蒂纳劳") });

		return Out;
	}();

	return Names;
}


FString Roll(FRandomStream& Stream)
{
	const TArray<FString>& Names = GetAll();

	// ⚠️ 空表时给一个**看得出没配内容**的名字 ——
	//    ⭐ 别返回空串：空名字会在面板上表现为"这个人没有名字"，
	//       而那看着像显示层的 bug，查不到内容表这边来。
	if (Names.Num() == 0)
	{
		return TEXT("⏳未命名");
	}

	return Names[Stream.RandRange(0, Names.Num() - 1)];
}

} // namespace XWNames
