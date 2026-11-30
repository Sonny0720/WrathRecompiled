/* Versioned, pointer-free native board archive plus room settings. */
#ifndef WRATH_ONLINE_SAVE_H
#define WRATH_ONLINE_SAVE_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "pc_online_options.h"
#include "pc_online_session.h"
#define WRATH_ONLINE_ARCHIVE_SIZE 65536
#define WRATH_ONLINE_CHECKPOINT "online-resume.wuon"
typedef struct {char magic[8];uint32_t version,selection,players,factions[4],armies[4],bots,checksum;char build[65];char names[4][64];unsigned char archive[WRATH_ONLINE_ARCHIVE_SIZE];uint32_t colors[4],bot_difficulty,teams[4],bot_levels[4],rules[6];} WrathOnlineSave;
static uint32_t online_save_hash_bytes(const WrathOnlineSave *save,size_t size){const unsigned char *p=(const unsigned char *)save;uint32_t h=2166136261u;for(unsigned i=0;i<size;i++)if(i<offsetof(WrathOnlineSave,checksum)||i>=offsetof(WrathOnlineSave,checksum)+4)h=(h^p[i])*16777619u;return h;}
static uint32_t online_save_hash(const WrathOnlineSave *s){return online_save_hash_bytes(s,sizeof *s);}
static int online_save_valid(const WrathOnlineSave *s){if(memcmp(s->magic,"WUOSAVE1",8)||s->version!=5||s->players<2||s->players>4||!wrath_online_is_board(s->selection)||!wrath_online_map_supported(s->selection,s->players)||s->bots&~((1u<<s->players)-1)||s->bots&1||s->build[64]||s->checksum!=online_save_hash(s)||s->bot_difficulty<1||s->bot_difficulty>3)return 0;for(unsigned i=0;i<4;i++)if(s->teams[i]>3||s->colors[i]>3||s->factions[i]>3||s->armies[i]>0x7fffff||!memchr(s->names[i],0,64))return 0;unsigned opponents=0;for(unsigned i=0;i<s->players;i++)opponents|=1u<<s->teams[i];return (opponents&(opponents-1))!=0&&wrath_options_valid(s->bot_levels,s->rules);}
static int online_save_read(const char *path,WrathOnlineSave *s){
 FILE *f=fopen(path,"rb");if(!f)return 0;memset(s,0,sizeof *s);size_t n=fread(s,1,sizeof *s,f);int extra=fgetc(f);fclose(f);
 if(extra!=EOF)return 0;
 if((n==offsetof(WrathOnlineSave,colors)&&s->version==1)||(n==offsetof(WrathOnlineSave,bot_difficulty)&&s->version==2)||(n==offsetof(WrathOnlineSave,teams)&&s->version==3)||(n==offsetof(WrathOnlineSave,bot_levels)&&s->version==4)){
  if(s->checksum!=online_save_hash_bytes(s,n))return 0;
  if(s->version==1)for(unsigned i=0;i<4;i++)s->colors[i]=i;
  if(s->version<3)s->bot_difficulty=2;
  if(s->version<4)for(unsigned i=0;i<4;i++)s->teams[i]=i;
  for(unsigned i=0;i<4;i++)s->bot_levels[i]=s->bot_difficulty;s->rules[3]=1;
  s->version=5;s->checksum=online_save_hash(s);
 }else if(n!=sizeof *s)return 0;
 return online_save_valid(s);
}
/* Delete only tracked slots whose current contents still match this session.
 * Slot 1's legacy alias must not make a completed match reappear in the lobby. */
static unsigned online_save_remove_finished(const char *base,const uint32_t expected[3],unsigned tracked){
 unsigned removed=0;WrathOnlineSave *s=malloc(sizeof *s);if(!s)return 0;
 for(unsigned i=0;i<3;i++)if(tracked&(1u<<i)){
  char path[1024],extra[1040];if(snprintf(path,sizeof path,"%s/OnlineMatches/slot%u.wuon",base,i+1)>=sizeof path)continue;
  FILE *present=fopen(path,"rb");int missing=!present&&errno==ENOENT;if(present)fclose(present);
  int matched=online_save_read(path,s)&&s->checksum==expected[i];
  if(!matched&&missing&&i==0){char legacy[1024];snprintf(legacy,sizeof legacy,"%s/OnlineMatches/latest.wuon",base);matched=online_save_read(legacy,s)&&s->checksum==expected[i];}
  if(!matched)continue;
  if(remove(path)&&errno!=ENOENT)continue;
  removed|=1u<<i;
  snprintf(extra,sizeof extra,"%s.bak",path);remove(extra);snprintf(extra,sizeof extra,"%s.tmp",path);remove(extra);
  if(i==0){snprintf(path,sizeof path,"%s/OnlineMatches/latest.wuon",base);if(online_save_read(path,s)&&s->checksum==expected[i]){remove(path);snprintf(extra,sizeof extra,"%s.bak",path);remove(extra);snprintf(extra,sizeof extra,"%s.tmp",path);remove(extra);}}
 }
 free(s);return removed;
}
#endif
