"""Reapply small UI integration points after regenerating the guest code."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
hud=root/'src/recomp/gen/recomp_0005.c'
hud_source=hud.read_text(encoding='utf-8')
hud_hook='    { extern void wrath_trace_hud_create(uint32_t,uint32_t,uint32_t,uint32_t); wrath_trace_hud_create(ecx,MEM32(esp+4),MEM32(esp+16),MEM32(esp)); }'
if hud_hook not in hud_source:hud.write_text(hud_source.replace('loc_00117B40: ;','loc_00117B40: ;\n'+hud_hook),encoding='utf-8')
hud_source=hud.read_text(encoding='utf-8')
portrait_hook='    { extern void wrath_fix_hud_portrait(uint32_t,uint32_t); wrath_fix_hud_portrait(esi,esp+0x10); }'
if portrait_hook not in hud_source:hud.write_text(hud_source.replace('loc_00117C69: ;','loc_00117C69: ;\n'+portrait_hook),encoding='utf-8')
# Native board initialization otherwise overwrites selected colors with the
# number of earlier players sharing the realm. Apply agreed variants before
# texture preloading and save-header construction consume the value.
palette=root/'src/recomp/gen/recomp_0014.c'
palette_source=palette.read_text(encoding='utf-8')
palette_hook='    { extern unsigned wrath_online_color_variant(unsigned,unsigned); ebp=wrath_online_color_variant(esi,ebp); }'
if palette_hook not in palette_source:
    palette.write_text(palette_source.replace('loc_002AC847: ;','loc_002AC847: ;\n'+palette_hook),encoding='utf-8')
health=root/'src/recomp/gen/recomp_0006.c'
health_source=health.read_text(encoding='utf-8')
health_fixed=health_source.replace('void sub_0012F380(void)\n{','void original_character_health(void)\n{')
if health_fixed!=health_source:health.write_text(health_fixed,encoding='utf-8')
# Temple healing joins two ADD predecessors; the old flag analysis emitted a
# constant false fallback for their common JNS, zeroing health instead of healing.
healing=root/'src/recomp/gen/recomp_0013.c'
healing_source=healing.read_text(encoding='utf-8')
healing_fixed=healing_source.replace('if (_flags /* jns: not sign (positive) */) goto loc_0028CC65;',
    'if ((int32_t)eax >= 0) goto loc_0028CC65; /* SF from either predecessor ADD */')
board_hook='    { extern void wrath_sync_board_character(uint32_t); wrath_sync_board_character(ecx); }'
if board_hook not in healing_fixed:healing_fixed=healing_fixed.replace('loc_00293A40: ;','loc_00293A40: ;\n'+board_hook)
if healing_fixed!=healing_source:healing.write_text(healing_fixed,encoding='utf-8')
p=root/'src/recomp/gen/recomp_0009.c'
s=p.read_text(encoding='utf-8');before=s
s=s.replace('void sub_001B61E0(void)\n{','void original_menu_render(void)\n{')
s=s.replace('void sub_001B30D0(void)\n{','void original_gui_draw(void)\n{')
for label,hook in [
    ('001B5F10','    { extern int wrath_online_active(void); if(wrath_online_active()){esp+=8;return;} }'),
    ('001BC630','    { extern int wrath_online_active(void); if(wrath_online_active()){eax=0;esp+=4;return;} }')]:
    marker=f'loc_{label}: ;'
    if hook not in s:s=s.replace(marker,marker+'\n'+hook)
for label,hook in [
    ('001B63B0','    { extern int wrath_menu_hide_control(uint32_t,uint32_t); if(wrath_menu_hide_control(esi,MEM32(MEM32(esi+0x2C)+edi*4)))goto loc_001B645C; }'),
    ('001B63F7','    { extern void wrath_menu_control(uint32_t); wrath_menu_control(MEM32(MEM32(esi+0x2C)+edi*4)); }'),
    ('001B645C','    { extern void wrath_menu_control(uint32_t); wrath_menu_control(0); }'),
    ('001B5F10','    { extern void wrath_menu_hover(uint32_t); wrath_menu_hover(ecx); }'),
    ('001BC630','    { extern void wrath_menu_hover(uint32_t); wrath_menu_hover(ecx); }')]:
    marker=f'loc_{label}: ;'
    if marker+'\n'+hook not in s:s=s.replace(marker,marker+'\n'+hook)
s=s.replace('    { extern void wrath_trace_gui_text(uint32_t); wrath_trace_gui_text(MEM32(MEM32(esp+4))); }\n','')
image='    { extern void wrath_record_ui_image(uint32_t,uint32_t); wrath_record_ui_image(ebx,MEM32(esp+0x8C)); }'
s=s.replace('    { extern void wrath_record_ui_image(uint32_t,uint32_t); wrath_record_ui_image(ebx,MEM32(esp+0x88)); }',image)
if image not in s:s=s.replace('loc_001B2A2F: ;','loc_001B2A2F: ;\n'+image)
font='    { extern void wrath_register_prompt_font(uint32_t); wrath_register_prompt_font(ecx); }'
if font not in s:s=s.replace('loc_001B2A40: ;','loc_001B2A40: ;\n'+font)
if s!=before:p.write_text(s,encoding='utf-8')
print('PC prompt font and image hooks applied.')

# Opt-in local two-copy synchronization laboratory; normal runs keep real time.
p=root/'src/recomp/gen/recomp_0000.c'
s=p.read_text(encoding='utf-8');before=s
for label,hook in [
    ('000177B6','    { extern void wrath_netlab_step(void); wrath_netlab_step(); }'),
    ('000177EB','    { extern double wrath_netlab_delta(double); fp_top()=wrath_netlab_delta(fp_top()); }')]:
    marker=f'loc_{label}: ;'
    if marker+'\n'+hook not in s:s=s.replace(marker,marker+'\n'+hook)
if s!=before:p.write_text(s,encoding='utf-8')

# Optional sound lifetime probes; no behavior change with tracing disabled.
p=root/'src/recomp/gen/recomp_0019.c'
s=p.read_text(encoding='utf-8');before=s
s=s.replace('void sub_004323FB(void)\n{','void original_crt_rand(void)\n{')
if s!=before:p.write_text(s,encoding='utf-8')

p=root/'src/recomp/gen/recomp_0011.c'
s=p.read_text(encoding='utf-8');before=s
hook='    { extern void wrath_sync_character(uint32_t); wrath_sync_character(ecx); }'
if hook not in s:s=s.replace('loc_00232A60: ;','loc_00232A60: ;\n'+hook)
if s!=before:p.write_text(s,encoding='utf-8')

p=root/'src/recomp/gen/recomp_0021.c'
s=p.read_text(encoding='utf-8');before=s
s=s.replace('void sub_004BF876(void)\n{','void original_xinput_open(void)\n{')
s=s.replace('void sub_004BF8D8(void)\n{','void original_xinput_state(void)\n{')
for label,expression,kind in [('0046678F','esi',1),('00464085','MEM32(edi)-0x54',2)]:
    hook=f'    {{ extern void wrath_trace_sound_lifetime(uint32_t,uint32_t,int); wrath_trace_sound_lifetime({expression},0x{label}u,{kind}); }}'
    if hook not in s:s=s.replace(f'loc_{label}: ;',f'loc_{label}: ;\n'+hook)
import re
pattern=r'(loc_([0-9A-F]+): ;\n)(    MEM32\((esi|edi)\) = 0x55F6D4;)'
def lifetime(m):
    return m[1]+f'    {{ extern void wrath_trace_sound_lifetime(uint32_t,uint32_t,int); wrath_trace_sound_lifetime({m[4]},0x{m[2]}u,3); }}\n'+m[3]
s=re.sub(pattern,lifetime,s)
if s!=before:p.write_text(s,encoding='utf-8')

# A synchronous completion owns its queued notification; a destructing voice
# cancels it before its base-class vtable becomes visible to deferred work.
p=root/'src/recomp/gen/recomp_0021.c'
s=p.read_text(encoding='utf-8');before=s
for label in ['0046681D','004673C9']:
    hook='    { extern void wrath_sound_claim_pending(uint32_t); wrath_sound_claim_pending(esi); }'
    marker=f'loc_{label}: ;'
    if marker+'\n'+hook not in s:s=s.replace(marker,marker+'\n'+hook)
if s!=before:p.write_text(s,encoding='utf-8')

# Board selection is host-authoritative online; reject void destinations before
# the original move routine clears the source tile's occupancy.
for part,addr,name in [('0013','002975A0','original_board_selector_tick'),('0012','00278350','original_board_move'),('0012','00272C40','original_board_end_turn')]:
    p=root/f'src/recomp/gen/recomp_{part}.c';s=p.read_text(encoding='utf-8');before=s
    s=s.replace(f'void sub_{addr}(void)\n{{',f'void {name}(void)\n{{')
    if s!=before:p.write_text(s,encoding='utf-8')

# Popup labels are drawn outside TMenuObj; retain native Yes/No mouse targeting.
p=root/'src/recomp/gen/recomp_0009.c'
s=p.read_text(encoding='utf-8')
for address,hook in [('001D9BA0','wrath_popup_render_begin'),('001D9840','wrath_popup_mouse')]:
    marker=f'loc_{address}: ;';call=f'    {{ extern void {hook}(uint32_t); {hook}(ecx); }}'
    if call not in s:s=s.replace(marker,marker+'\n'+call)
p.write_text(s,encoding='utf-8')

p=root/'src/recomp/gen/recomp_0009.c'
s=p.read_text(encoding='utf-8')
hook='    { extern void wrath_popup_choice_region(uint32_t,uint32_t); wrath_popup_choice_region(edi,ebx); }'
if hook not in s:s=s.replace('    PUSH32(esp, 0x001DA015u);',hook+'\n    PUSH32(esp, 0x001DA015u);')
p.write_text(s,encoding='utf-8')

p=root/'src/recomp/gen/recomp_0009.c'
s=p.read_text(encoding='utf-8')
needle='    PUSH32(esp, 0x001D9FF2u);'
hook='    { extern void wrath_popup_choice_region(uint32_t,uint32_t); wrath_popup_choice_region(edi,ebx); }'
if hook+'\n'+needle not in s:s=s.replace(needle,hook+'\n'+needle)
p.write_text(s,encoding='utf-8')

# Both native idle paths must leave an open online lobby intact.
p=root/'src/recomp/gen/recomp_0010.c'
s=p.read_text(encoding='utf-8');before=s
for address,body in [('001F8BB0','MEM32(ecx+0x564)=0;esp+=8;return;'),('001E3B60','esp+=4;return;')]:
    marker=f'loc_{address}: ;';hook='    { extern int wrath_online_block_attract(void); if(wrath_online_block_attract()){'+body+'} }'
    if hook not in s:s=s.replace(marker,marker+'\n'+hook)
if s!=before:p.write_text(s,encoding='utf-8')

# Teleport arrival, visibility and tile effects commit together online.
p=root/'src/recomp/gen/recomp_0015.c'
s=p.read_text(encoding='utf-8')
marker='loc_002D7EA7: ;'
hook='\n    { extern int wrath_online_teleport_commit(uint32_t); if(wrath_online_teleport_commit(esi)) goto loc_002D7ED1; }'
if marker+hook not in s:s=s.replace(marker,marker+hook)
p.write_text(s,encoding='utf-8')

# Late teleport callbacks must not mistake their own shared arrival for a defender.
p=root/'src/recomp/gen/recomp_0015.c'
s=p.read_text(encoding='utf-8')
marker='loc_002D7E40: ;'
hook='\n    { extern uint32_t wrath_online_teleport_occupant(uint32_t,uint32_t); eax=wrath_online_teleport_occupant(esi,eax); }'
if marker+hook not in s:s=s.replace(marker,marker+hook)
p.write_text(s,encoding='utf-8')

# A local UI animation must not advance the online turn independently.
p=root/'src/recomp/gen/recomp_0014.c'
s=p.read_text(encoding='utf-8')
for marker,hook in [
 ('loc_002A9B16: ;','\n    { extern uint32_t wrath_test_turn_animation_ready(uint32_t); eax=wrath_test_turn_animation_ready(eax); }'),
 ('loc_002A9B1A: ;','\n    { extern int wrath_online_turn_ready(void); if(wrath_online_turn_ready()) goto loc_002A9B8B; }')]:
 if marker+hook not in s:s=s.replace(marker,marker+hook)
p.write_text(s,encoding='utf-8')

# Append the PC credit after the complete native credits document.
for filename,marker,hook in [
 ('recomp_0010.c','loc_001F6E9A: ;','    { extern void wrath_append_port_credit(uint32_t); wrath_append_port_credit(ebx); }'),
 ('recomp_0014.c','loc_002CF0D0: ;','    { extern void wrath_temple_ui_stats(uint32_t); wrath_temple_ui_stats(ecx); }')]:
 p=root/'src/recomp/gen'/filename;s=p.read_text(encoding='utf-8')
 if hook not in s:p.write_text(s.replace(marker,marker+'\n'+hook),encoding='utf-8')

# Coalesce turn captions created by the temporary online restore passes.
p=root/'src/recomp/gen/recomp_0010.c'
s=p.read_text(encoding='utf-8');before=s
s=s.replace('void sub_001E5DF0(void)\n{','void original_board_turn_caption_new(void)\n{')
s=s.replace('void sub_001E5E40(void)\n{','void original_board_turn_caption_play(void)\n{')
if s!=before:p.write_text(s,encoding='utf-8')

# Replay committed board spells through each peer's native effect/camera code.
p=root/'src/recomp/gen/recomp_0015.c';s=p.read_text(encoding='utf-8');before=s
for addr in ['002D7250','002D77D0','002D7900','002D8F70','002D7BE0','002D8060','002D83A0','002D8790']:
    s=s.replace(f'void sub_{addr}(void)\n{{',f'void original_online_spell_{addr}(void)\n{{')
if s!=before:p.write_text(s,encoding='utf-8')

# Combat HUD reads health only after authoritative fighter reconciliation.
p=root/'src/recomp/gen/recomp_0012.c';s=p.read_text(encoding='utf-8')
s=s.replace('void sub_00266E20(void)\n{','void original_combat_hud_tick(void)\n{')
p.write_text(s,encoding='utf-8')

# Confirmed strike/block impact visuals use local effect resources on each peer.
for filename,address,name in [('recomp_0005.c','0011CEB0','original_combat_effect_lookup'),('recomp_0008.c','001915E0','original_combat_effect_message'),('recomp_0007.c','00188C40','original_combat_effect_allocate'),('recomp_0008.c','001915C0','original_combat_effect_release'),('recomp_0011.c','002462B0','original_spirit_spawn'),('recomp_0011.c','00245F60','original_spirit_replant'),('recomp_0011.c','00245F90','original_spirit_destroy')]:
 p=root/'src/recomp/gen'/filename;s=p.read_text(encoding='utf-8')
 s=s.replace(f'void sub_{address}(void)\n{{',f'void {name}(void)\n{{')
 p.write_text(s,encoding='utf-8')

# Mouse wheel seeks the existing native credits roll.
p=root/'src/recomp_menu_missing.c';s=p.read_text(encoding='utf-8')
hook='    { extern void wrath_credits_scroll(uint32_t,unsigned); wrath_credits_scroll(MEM32(esp+8),MEM32(esp+4)); }'
if hook not in s:p.write_text(s.replace('loc_001F7FB0: ;','loc_001F7FB0: ;\n'+hook),encoding='utf-8')

# Shared pause confirmation decisions keep each local profile intact.
p=root/'src/recomp/gen/recomp_0010.c'
s=p.read_text(encoding='utf-8')
s=s.replace('void sub_00208240(void)\n{','void original_settings_profile_dirty(void)\n{')
s=s.replace('void sub_00208270(void)\n{','void original_settings_visual_dirty(void)\n{')
s=s.replace('void sub_002080D0(void)\n{','void original_settings_display_dirty(void)\n{')
p.write_text(s,encoding='utf-8')

# Battle-entry scripts must start on every replica, not just the committing peer.
p=root/'src/recomp/gen/recomp_0012.c'
s=p.read_text(encoding='utf-8')
s=s.replace('void sub_00277FD0(void)\n{','void original_board_battle_entry(void)\n{')
p.write_text(s,encoding='utf-8')

# Keep online victory cinematics shared until their native results transition.
p=root/"src/recomp/gen/recomp_0014.c"
s=p.read_text(encoding="utf-8");before=s
s=s.replace("void sub_002A9C50(void)\n{","void original_victory_announce_end(void)\n{")
s=s.replace("void sub_002A9CF0(void)\n{","void original_victory_dialog_end(void)\n{")
s=s.replace("void sub_002A9D80(void)\n{","void original_victory_cinematic_end(void)\n{")
if s!=before:p.write_text(s,encoding="utf-8")

# Restrict both native intro skip-query paths to the agreed combatants.
p=root/"src/recomp/gen/recomp_0011.c"
s=p.read_text(encoding="utf-8");before=s
if '    { extern int wrath_netlab_combat_intro_stream_allowed(unsigned); if(!wrath_netlab_combat_intro_stream_allowed(esi))goto loc_0022BB45; }' not in s:s=s.replace("loc_0022BAF6: ;","loc_0022BAF6: ;\n"+'    { extern int wrath_netlab_combat_intro_stream_allowed(unsigned); if(!wrath_netlab_combat_intro_stream_allowed(esi))goto loc_0022BB45; }')
if '    { extern int wrath_netlab_combat_intro_stream_allowed(unsigned); if(!wrath_netlab_combat_intro_stream_allowed(esi))goto loc_0022BD03; }' not in s:s=s.replace("loc_0022BCB8: ;","loc_0022BCB8: ;\n"+'    { extern int wrath_netlab_combat_intro_stream_allowed(unsigned); if(!wrath_netlab_combat_intro_stream_allowed(esi))goto loc_0022BD03; }')
if s!=before:p.write_text(s,encoding="utf-8")

# Capture pointer-free outline geometry before its native GPU upload.
p=root/"src/recomp/gen/recomp_0014.c"
s=p.read_text(encoding="utf-8");before=s
if '    { extern void wrath_online_outline_capture(uint32_t,unsigned,unsigned,uint32_t); wrath_online_outline_capture(ebx,MEM32(esp+0x1C),MEM32(esp+0x18),MEM32(ebp+0x18)); }' not in s:s=s.replace("loc_002BB566: ;","loc_002BB566: ;\n"+'    { extern void wrath_online_outline_capture(uint32_t,unsigned,unsigned,uint32_t); wrath_online_outline_capture(ebx,MEM32(esp+0x1C),MEM32(esp+0x18),MEM32(ebp+0x18)); }')
if s!=before:p.write_text(s,encoding="utf-8")

# Replicate the native mesh break on the matching local arena prop.
for filename,address,name in [('recomp_0004.c','000EBB60','original_scenery_construct'),
                              ('recomp_0004.c','000EBCE0','original_scenery_destroy'),
                              ('recomp_0005.c','00105910','original_scenery_break')]:
    p=root/'src/recomp/gen'/filename
    s=p.read_text(encoding='utf-8')
    s=s.replace(f'void sub_{address}(void)\n{{',f'void {name}(void)\n{{')
    if address=='00105910':
        label='loc_00105A65: ;'
        guard='    { extern int wrath_scenery_replica(void); if(wrath_scenery_replica())goto loc_00105A8C; }'
        if guard not in s:s=s.replace(label,label+'\n'+guard)
    p.write_text(s,encoding='utf-8')

# The spoken board turn has a separate native queue from the caption.
p=root/'src/recomp/gen/recomp_0009.c'
s=p.read_text(encoding='utf-8')
s=s.replace('void sub_001C6330(void)\n{','void original_board_turn_voice(void)\n{')
p.write_text(s,encoding='utf-8')

# Keep native sound/target-message bodies behind the manual diagnostic wrappers.
for file,address,name in [('recomp_0009.c','001C5E10','original_wrath_dialog_play'),('recomp_0004.c','000DA0A0','original_native_sound_set_play'),('recomp_0015.c','002D5FF0','original_spell_target_message')]:
    p=root/'src/recomp/gen'/file
    s=p.read_text(encoding='utf-8')
    updated=s.replace(f'void sub_{address}(void)',f'void {name}(void)')
    if updated!=s:p.write_text(updated,encoding='utf-8')

# Reject empty army records before loading or changing the builder selection.
p=root/"src/recomp/gen/recomp_0010.c"
s=p.read_text(encoding="utf-8")
hook='    { extern int wrath_army_saved_slot_available(unsigned,unsigned); if(MEM32(MEM32(0x5AABF0)+0xE3C)<=1&&!wrath_army_saved_slot_available(ebx,eax)){esp+=4;goto loc_0020780B;} }'
if hook not in s:p.write_text(s.replace("loc_002075D3: ;","loc_002075D3: ;\n"+hook),encoding="utf-8")

# Correct authoritative presentation after all native PreRender callbacks but
# before TGame::Render builds the view matrix or draws any world geometry.
p=root/'src/recomp/gen/recomp_0003.c'
s=p.read_text(encoding='utf-8')
f=s.replace('void sub_000BC820(void)\n{','void original_world_prerender(void)\n{')
if f!=s:p.write_text(f,encoding='utf-8')
