#include "../src/pc_online_save.h"
int main(void){
 WrathOnlineSave *s=calloc(1,sizeof *s);memcpy(s->magic,"WUOSAVE1",8);s->version=5;s->bot_difficulty=2;for(unsigned i=0;i<4;i++)s->bot_levels[i]=2;s->rules[3]=1;s->players=2;for(unsigned i=0;i<4;i++)s->teams[i]=i;s->factions[1]=1;s->checksum=online_save_hash(s);if(!online_save_valid(s))return 1;

 /* Bonus boards retain stable IDs and enforce their native player count. */
 for(unsigned id=10;id<16;id++)for(unsigned players=2;players<=4;players++){
  s->selection=id;s->players=players;s->checksum=online_save_hash(s);
  int expected=id==14?players==3:id==15?players==4:players==2;
  if(online_save_valid(s)!=expected)return 40+id;
 }
 for(unsigned row=0;row<WRATH_ONLINE_BOARD_COUNT;row++)if(wrath_online_board_row(wrath_online_board_id(row))!=row)return 60;
 s->selection=9;s->players=2;s->checksum=online_save_hash(s);if(online_save_valid(s))return 61;
 s->selection=0;s->checksum=online_save_hash(s);
 s->archive[42]^=1;if(online_save_valid(s))return 2;s->archive[42]^=1;
 s->factions[1]=0;s->checksum=online_save_hash(s);if(!online_save_valid(s))return 3;s->factions[1]=1;
 s->bots=1;s->checksum=online_save_hash(s);if(online_save_valid(s))return 4;s->bots=0;
 memset(s->names[0],'a',64);s->checksum=online_save_hash(s);if(online_save_valid(s))return 5;memset(s->names[0],0,64);
 s->players=3;s->factions[2]=2;s->selection=4;s->checksum=online_save_hash(s);if(online_save_valid(s))return 6;
 s->selection=6;s->checksum=online_save_hash(s);if(!online_save_valid(s))return 7;
 s->factions[1]=4;s->checksum=online_save_hash(s);if(online_save_valid(s))return 8;
 s->factions[1]=1;s->version=5;s->colors[0]=3;s->colors[1]=2;s->checksum=online_save_hash(s);if(!online_save_valid(s))return 9;
 s->colors[0]=4;s->checksum=online_save_hash(s);if(online_save_valid(s))return 10;s->colors[0]=0;
 s->version=1;s->checksum=online_save_hash_bytes(s,offsetof(WrathOnlineSave,colors));
 const char *path="diagnostics/online-save-format-legacy.tmp";FILE *file=fopen(path,"wb");if(!file)return 11;
 int written=fwrite(s,1,offsetof(WrathOnlineSave,colors),file)==offsetof(WrathOnlineSave,colors);fclose(file);WrathOnlineSave *loaded=malloc(sizeof *loaded);
 int valid=written&&loaded&&online_save_read(path,loaded);remove(path);if(!valid||loaded->version!=5||loaded->bot_difficulty!=2)return 12;for(unsigned i=0;i<4;i++)if(loaded->colors[i]!=i)return 13;free(loaded);
 s->version=2;s->colors[0]=3;s->checksum=online_save_hash_bytes(s,offsetof(WrathOnlineSave,bot_difficulty));file=fopen(path,"wb");if(!file)return 14;
 written=fwrite(s,1,offsetof(WrathOnlineSave,bot_difficulty),file)==offsetof(WrathOnlineSave,bot_difficulty);fclose(file);loaded=malloc(sizeof *loaded);valid=written&&online_save_read(path,loaded);remove(path);if(!valid||loaded->version!=5||loaded->colors[0]!=3||loaded->bot_difficulty!=2)return 15;free(loaded);
 s->version=5;s->bot_difficulty=4;s->checksum=online_save_hash(s);if(online_save_valid(s))return 16;
 s->players=4;s->selection=0;s->bots=8;
 for(unsigned level=1;level<=3;level++){s->bot_difficulty=level;s->checksum=online_save_hash(s);file=fopen(path,"wb");if(!file)return 17;
  written=fwrite(s,1,sizeof *s,file)==sizeof *s;fclose(file);loaded=malloc(sizeof *loaded);valid=written&&online_save_read(path,loaded);remove(path);
  if(!valid||loaded->bots!=8||loaded->bot_difficulty!=level)return 18;free(loaded);}
 s->version=3;s->bot_difficulty=3;s->checksum=online_save_hash_bytes(s,offsetof(WrathOnlineSave,teams));file=fopen(path,"wb");if(!file)return 19;
 written=fwrite(s,1,offsetof(WrathOnlineSave,teams),file)==offsetof(WrathOnlineSave,teams);fclose(file);loaded=malloc(sizeof *loaded);valid=written&&online_save_read(path,loaded);remove(path);
 if(!valid||loaded->version!=5||loaded->bot_difficulty!=3)return 20;for(unsigned i=0;i<4;i++)if(loaded->teams[i]!=i)return 21;free(loaded);
 s->version=4;s->teams[0]=0;s->teams[1]=1;s->checksum=online_save_hash_bytes(s,offsetof(WrathOnlineSave,bot_levels));file=fopen(path,"wb");if(!file)return 25;fwrite(s,1,offsetof(WrathOnlineSave,bot_levels),file);fclose(file);loaded=malloc(sizeof *loaded);valid=online_save_read(path,loaded);remove(path);if(!valid||loaded->version!=5||loaded->rules[3]!=1||loaded->bot_levels[2]!=3)return 26;free(loaded);
 s->version=5;s->teams[0]=s->teams[1]=0;s->teams[2]=s->teams[3]=1;s->checksum=online_save_hash(s);if(!online_save_valid(s))return 22;
 s->teams[3]=4;s->checksum=online_save_hash(s);if(online_save_valid(s))return 23;
 for(unsigned i=0;i<4;i++)s->teams[i]=0;s->checksum=online_save_hash(s);if(online_save_valid(s))return 24;
 free(s);puts("PASS: online save checksum, slot/faction/map limits and bounded names.");return 0;
}
