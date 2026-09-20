# -*- coding: utf-8 -*-
"""
从 parts.json 生成 XWCore 的部件目录（AppearanceContent.cpp）。

⚠️⚠️ 生成出来的 .cpp **不要手改** —— 改了两边会悄悄错开，
    而症状是"某个人穿了件不存在的衣服"。要改内容就改 parts.json 再重跑本脚本。

⭐ 为什么 XWCore 要有一份目录：程序生成的 NPC 也得有脸，而人是在 XWCore 里生的。
   外观若只活在表现层，同一个人每次显示都可能换张脸，也进不了存档。

用法：
    python Scripts/gen_appearance_catalogue.py
"""

import io
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "RawAssets", "2DMinimal-CharacterMaker", "_parsed", "parts.json")
DST = os.path.join(ROOT, "Source", "XWCore", "Private", "Entity", "AppearanceContent.cpp")

# 槽序必须与 EAppearanceSlot / EXWCM2DPartsType 一致
SLOT_ORDER = [
    "Eye", "Hair", "Helmet", "Beard", "Chest", "Sword", "Axe", "Bow", "Shield",
    "Wand", "Staff", "Spear", "Blunt", "Crossbow", "SubItem", "Arrow",
    "HelmetHair", "Skin",
]

# uiCategory → EAppearanceGroup。⚠️ 原包里 Arrow / HelmetHair 的 uiCategory 是 null，
#    它们是「跟随件」：箭跟着弓弩、盔下发跟着头盔。
GROUP_OF = {
    "Hair": "Hair", "Eye": "Eye", "Beard": "Beard", "Skin": "Skin",
    "Helmet": "Helmet", "Chest": "Chest",
    "HandRight": "HandRight", "HandLeft": "HandLeft",
    None: "Follower",
}


def main():
    with io.open(SRC, encoding="utf-8") as f:
        data = json.load(f)

    by_type = {}
    for entry in data["categories"]:
        # ⚠️⚠️ **只取第一个有图的渲染器** —— 不能把所有渲染器拼起来。
        #
        #   ⭐ 一个类别可能有好几个渲染器，而**只有第一个是可挑的部件**：
        #     弓 = Bow(13 张可选) + Bow_Line_Up / Bow_Line_Down（固定弓弦）
        #     弩 = Crossbow(10) + Crossbow_Down(10，同下标同款) + 两条固定弦
        #     箭 = Arrow(10) + Bolt(10)
        #   ⚠️ 拼起来的话，目录里会多出 23 个**根本挑不到的名字**，
        #      ⭐⭐ 而那些名字滚到了就解析不到，人身上那个槽就是空的。
        #      ⚠️ 这正是同步测试 `XW.CM2D.AppearanceBridge` 逐出来的。
        #   ⚠️⚠️ 判据是“**图最多**的那个渲染器”，不是“第一个” ——
        #      ⭐ 弩的两条固定弦**排在前面**：
        #        Crossbow -> [Crossbow_Line_Up(1), Crossbow_Line_Down(1), Crossbow(10), Crossbow_Down(10)]
        #      ⚠️ 按“第一个有图的”取，弩只会剩下 **1 件**。
        #   ⭐ 这条判据与 `XWCM2DAppearanceBridge.cpp` 里的 `PrimarySprites` **必须一致**。
        names = []
        for renderer in entry["renderers"]:
            if len(renderer["sprites"]) > len(names):
                names = [s["name"] for s in renderer["sprites"]]
        by_type[entry["typeName"]] = {
            "names": names,
            "group": GROUP_OF.get(entry["uiCategory"], "Follower"),
            "can_toggle": bool(entry["canToggle"]),
            "can_color": bool(entry["canChangeColor"]),
        }

    missing = [s for s in SLOT_ORDER if s not in by_type]
    if missing:
        raise SystemExit("parts.json 里缺这些槽：%s" % missing)

    out = []
    w = out.append
    w("// Copyright Epic Games, Inc. All Rights Reserved.")
    w("//")
    w("// ⚠️⚠️ **本文件是生成的，不要手改。**")
    w("//    生成器：`Scripts/gen_appearance_catalogue.py`")
    w("//    数据源：`RawAssets/2DMinimal-CharacterMaker/_parsed/parts.json`")
    w("//    ⭐ 那份 JSON 同时也是 `XW` 侧资产的来源 —— **两边同源**。")
    w("")
    w('#include "Entity/AppearanceTypes.h"')
    w("")
    w("namespace XWAppearance")
    w("{")
    w("namespace")
    w("{")

    total = 0
    for slot in SLOT_ORDER:
        info = by_type[slot]
        total += len(info["names"])
        # ⚠️ 空槽（Skin 只承载颜色，没有部件）不出数组 ——
        #    ⭐ C++ 不允许零长数组，它在下面的表里直接用 nullptr。
        if not info["names"]:
            continue
        w("\tconst FName Parts_%s[] = {" % slot)
        line = "\t\t"
        for name in info["names"]:
            token = 'FName(TEXT("%s")), ' % name
            if len(line) + len(token) > 96:
                w(line.rstrip())
                line = "\t\t"
            line += token
        if line.strip():
            w(line.rstrip())
        w("\t};")
        w("")

    w("\tstruct FSlotInfo")
    w("\t{")
    w("\t\tconst FName* Parts;")
    w("\t\tint32 Count;")
    w("\t\tEAppearanceGroup Group;")
    w("\t\tbool bCanBeEmpty;")
    w("\t\tbool bCanChangeColor;")
    w("\t};")
    w("")
    w("\tconst FSlotInfo Slots[(int32)EAppearanceSlot::Num] = {")
    for slot in SLOT_ORDER:
        info = by_type[slot]
        n = len(info["names"])
        parts = ("Parts_%s" % slot) if n else "nullptr"
        w("\t\t{ %s, %d, EAppearanceGroup::%s, %s, %s },   // %s"
          % (parts, n, info["group"],
             "true" if info["can_toggle"] else "false",
             "true" if info["can_color"] else "false",
             slot))
    w("\t};")
    w("}")
    w("")
    w("TArrayView<const FName> GetParts(EAppearanceSlot Slot)")
    w("{")
    w("\tconst FSlotInfo& Info = Slots[(int32)Slot];")
    w("\treturn TArrayView<const FName>(Info.Parts, Info.Count);")
    w("}")
    w("")
    w("EAppearanceGroup GetGroup(EAppearanceSlot Slot) { return Slots[(int32)Slot].Group; }")
    w("bool CanBeEmpty(EAppearanceSlot Slot) { return Slots[(int32)Slot].bCanBeEmpty; }")
    w("bool CanChangeColor(EAppearanceSlot Slot) { return Slots[(int32)Slot].bCanChangeColor; }")
    w("")
    w("int32 GetTotalPartCount()")
    w("{")
    w("\tint32 Total = 0;")
    w("\tfor (const FSlotInfo& Info : Slots) { Total += Info.Count; }")
    w("\treturn Total;")
    w("}")
    w("")
    w("bool IsCatalogueLoaded() { return GetTotalPartCount() > 0; }")
    w("")
    w("} // namespace XWAppearance")
    w("")

    with io.open(DST, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))

    print("生成 %s" % os.path.relpath(DST, ROOT))
    print("  18 个槽，共 %d 件部件" % total)
    for slot in SLOT_ORDER:
        info = by_type[slot]
        print("    %-12s %-10s n=%3d  空着=%s 染色=%s"
              % (slot, info["group"], len(info["names"]),
                 info["can_toggle"], info["can_color"]))


if __name__ == "__main__":
    main()
