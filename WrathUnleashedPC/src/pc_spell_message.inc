/* Spell decisions and their target feedback have the same host authority.
 * Keep native string allocations local; copy bounded text and fade scalars. */
static void online_spell_message(uint32_t spell,uint32_t *state,int adopt){
    if(!spell)return;
    char *text=(char *)(state+4);uint32_t local=MEM32(spell+0x220);
    if(!adopt){
        state[0]=MEM8(spell+0x216);state[1]=MEM32(spell+0x218);
        state[2]=MEM32(spell+0x21C);state[3]=MEM8(spell+0x224);
        memset(text,0,512);
        if(guest_object(local))for(unsigned i=0;i<511&&MEM8(local+i);i++)text[i]=(char)MEM8(local+i);
        return;
    }
    text[511]=0;
    if(!guest_object(local)||strncmp((const char *)XBOX_PTR(local),text,512)){
        extern void sub_004135A0(void);OnlineGuest saved=online_guest_save();uint32_t scratch=g_esp-4096;
        memcpy((void *)XBOX_PTR(scratch+256),text,512);
        g_esp=scratch;g_ecx=spell+0x220;PUSH32(g_esp,scratch+256);PUSH32(g_esp,0);sub_004135A0();online_guest_restore(&saved);
    }
    MEM8(spell+0x216)=(uint8_t)state[0];MEM32(spell+0x218)=state[1];
    MEM32(spell+0x21C)=state[2];MEM8(spell+0x224)=(uint8_t)state[3];
}
