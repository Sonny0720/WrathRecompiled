#ifndef WRATH_PC_ONLINE_SESSION_H
#define WRATH_PC_ONLINE_SESSION_H
#include <stddef.h>
/* Stable wire/save IDs: keep the diagnostic duel at 9; append bonus boards. */
#define WRATH_ONLINE_DUEL 9u
#define WRATH_ONLINE_CHOICES 16u
#define WRATH_ONLINE_BOARD_COUNT 15u
static const char *const wrath_online_names[WRATH_ONLINE_CHOICES]={
    "War Field","Temple Quest","Seventh","Collision","Spellbound",
    "Neutral Zone","Siphon (Jump Gate)","Portal Shift","The Race (Battle Isle)","Combat test (desert)",
    "Frenzy (Feeding Frenzy)","Checkered","Grandmaster","Red 5 (Rogue Squadron)","Triple Play (Triple Header)","Death Star"
};
static const char *const wrath_online_maps[WRATH_ONLINE_CHOICES]={
    "M_MapA_MP2","M_MapE_MP2","M_MapF_MP2","M_MapD_MP2","M_MapH_MP2",
    "M_MapI_MP2","M_MapC_MP2","M_MapG_MP2","M_MapB_MP2",NULL,
    "M_Bonus_Frenzy_MP2","M_Bonus_Checkered_MP2","M_Bonus_ArchonStyle_MP2",
    "M_Bonus_RogueSquadron_MP2","M_Bonus_TripleHeader_MP3","M_Bonus_Death_Star_MP4"
};
/* Distinct retail layouts share stable network IDs with their player count. */
static const char *wrath_online_map_name(unsigned map,unsigned players){
    if(players==3){if(map==0)return "Nucleus (Trace)";if(map==8)return "Trinity (Unholy Trinity)";if(map==6)return "Ambush (Lost Ground)";}
    if(players==4){if(map==0)return "Quad (Push On)";if(map==8)return "Mana Flux";if(map==6)return "Trailblazer";}
    return map<WRATH_ONLINE_CHOICES?wrath_online_names[map]:"Unknown map";
}
static unsigned wrath_online_board_id(unsigned row){return row<9?row:row<WRATH_ONLINE_BOARD_COUNT?row+1:WRATH_ONLINE_CHOICES;}
static unsigned wrath_online_board_row(unsigned id){return id<9?id:id>9&&id<WRATH_ONLINE_CHOICES?id-1:WRATH_ONLINE_BOARD_COUNT;}
static int wrath_online_is_board(unsigned id){return id<WRATH_ONLINE_CHOICES&&id!=WRATH_ONLINE_DUEL;}
static const char *const wrath_online_factions[4]={"Aenna - Water (Light Order)","Epothos - Fire (Light Chaos)","Durlock - Earth (Dark Order)","Helamis - Air (Dark Chaos)"};
static const char *const wrath_online_realms[4]={"LO","LC","DO","DC"};
static const char *const wrath_online_gods[4]={"AENNA","EPOTHOS","DURLOCK","HELAMIS"};
static const char *const wrath_online_colors[4]={"Cyan","Red","Green","Magenta"};
/* Original realm-specific texture variants, matching g_realmTeamColors. */
static const char *const wrath_online_variant_colors[4][4]={
    {"Cyan","Gold","Blue","White"},
    {"Red","Brown","Yellow","Orange"},
    {"Green","Brown","Teal","Gold"},
    {"Purple","Gray","Magenta","Dark purple"}
};
static const char *wrath_online_color_name(unsigned faction,unsigned variant){return wrath_online_variant_colors[faction&3][variant&3];}
static int wrath_online_map_supported(unsigned map,unsigned players){return players>=2&&players<=4&&map<WRATH_ONLINE_CHOICES&&(map==14?players==3:map==15?players==4:players==2||map==0||map==6||map==8);}
#endif
