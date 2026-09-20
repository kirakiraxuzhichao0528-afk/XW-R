import unreal

unreal.log('========== 弓弦染色验证 ==========')
ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
a = ea.spawn_actor_from_class(unreal.XWCM2DCharacterActor, unreal.Vector(0, 0, 0))
c = a.get_editor_property('character')
c.build_rig()

checks = []
STRINGS = ['Bow_Line_Up', 'Bow_Line_Down', 'Crossbow_Line_Up', 'Crossbow_Line_Down']
OTHERS  = ['Body', 'Head', 'Chest', 'Shadow', 'Sword']

unreal.log('--- 弦（应为黑，alpha 保持 1）---')
for n in STRINGS:
    col = c.get_node_color(n)
    dark = max(col.r, col.g, col.b) < 0.01
    checks.append(('%s 是深色' % n, dark, True))
    checks.append(('%s alpha 未被改' % n, round(col.a, 3), 1.0))
    unreal.log('  %-20s rgba=(%.3f, %.3f, %.3f, %.3f)' % (n, col.r, col.g, col.b, col.a))

unreal.log('--- 其它节点（应仍为白）---')
for n in OTHERS:
    col = c.get_node_color(n)
    white = min(col.r, col.g, col.b) > 0.99
    checks.append(('%s 仍是白色' % n, white, True))
    unreal.log('  %-20s rgba=(%.3f, %.3f, %.3f, %.3f)' % (n, col.r, col.g, col.b, col.a))

# 换一把弓，确认换装不会把染色洗掉
unreal.log('--- 换 3 把弓后弦是否仍是深色 ---')
for idx in (0, 5, 12):
    c.equip_part(unreal.XWCM2DPartsType.BOW, idx)
    col = c.get_node_color('Bow_Line_Up')
    ok = max(col.r, col.g, col.b) < 0.01
    checks.append(('装第 %d 把弓后弦仍深色' % idx, ok, True))
    unreal.log('  弓 #%-2d -> rgba=(%.3f, %.3f, %.3f, %.3f)' % (idx, col.r, col.g, col.b, col.a))

ea.destroy_actor(a)

unreal.log('')
w = max(len(x[0]) for x in checks)
bad = 0
for label, got, want in checks:
    ok = (got == want)
    if not ok: bad += 1
    unreal.log('  %-*s %-8s / %-8s %s' % (w, label, str(got)[:8], str(want)[:8], 'ok' if ok else '不符'))
unreal.log('')
if bad:
    unreal.log_warning('弓弦染色：%d / %d 项不符' % (bad, len(checks)))
else:
    unreal.log('弓弦染色：%d 项全过' % len(checks))
unreal.log('==================================')
