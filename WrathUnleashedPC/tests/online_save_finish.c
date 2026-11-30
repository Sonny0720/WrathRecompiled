#include <direct.h>
#include "../src/pc_online_save.h"

static int write_save(const char *path,WrathOnlineSave *s){FILE *f=fopen(path,"wb");if(!f)return 0;int ok=fwrite(s,1,sizeof *s,f)==sizeof *s;return fclose(f)==0&&ok;}
static int exists(const char *path){FILE *f=fopen(path,"rb");if(!f)return 0;fclose(f);return 1;}
int main(void){
 const char *base="diagnostics/save-finish-test";_mkdir("diagnostics");_mkdir(base);_mkdir("diagnostics/save-finish-test/OnlineMatches");
 WrathOnlineSave *s=calloc(1,sizeof *s);if(!s)return 1;memcpy(s->magic,"WUOSAVE1",8);s->version=5;s->players=2;for(unsigned i=0;i<4;i++)s->teams[i]=i;s->bot_difficulty=2;for(unsigned i=0;i<4;i++)s->bot_levels[i]=2;s->rules[3]=1;
 for(unsigned active=0;active<3;active++){
  uint32_t sums[3],expected[3]={0};char paths[3][256],backup[280];
  for(unsigned i=0;i<3;i++){s->archive[0]=(unsigned char)(i+1);s->checksum=online_save_hash(s);sums[i]=s->checksum;snprintf(paths[i],sizeof paths[i],"%s/OnlineMatches/slot%u.wuon",base,i+1);if(!write_save(paths[i],s))return 2;snprintf(backup,sizeof backup,"%s.bak",paths[i]);if(!write_save(backup,s))return 3;if(i==0&&!write_save("diagnostics/save-finish-test/OnlineMatches/latest.wuon",s))return 4;}
  expected[active]=sums[active];if(online_save_remove_finished(base,expected,1u<<active)!=(1u<<active))return 5;
  for(unsigned i=0;i<3;i++){if(exists(paths[i])!=(i!=active))return 6;snprintf(backup,sizeof backup,"%s.bak",paths[i]);if(exists(backup)!=(i!=active))return 7;remove(paths[i]);remove(backup);}
  if(exists("diagnostics/save-finish-test/OnlineMatches/latest.wuon")!=(active!=0))return 8;remove("diagnostics/save-finish-test/OnlineMatches/latest.wuon");
 }
 /* A different match replaced slot 1 while its old legacy alias remained. */
 uint32_t old[3]={s->checksum,0,0};write_save("diagnostics/save-finish-test/OnlineMatches/latest.wuon",s);s->archive[0]=99;s->checksum=online_save_hash(s);write_save("diagnostics/save-finish-test/OnlineMatches/slot1.wuon",s);
 if(online_save_remove_finished(base,old,1)!=0||!exists("diagnostics/save-finish-test/OnlineMatches/slot1.wuon"))return 9;
 remove("diagnostics/save-finish-test/OnlineMatches/slot1.wuon");if(online_save_remove_finished(base,old,1)!=1||exists("diagnostics/save-finish-test/OnlineMatches/latest.wuon"))return 10;
 free(s);_rmdir("diagnostics/save-finish-test/OnlineMatches");_rmdir(base);puts("PASS: completed slots 1/2/3, backups, legacy alias and unrelated-slot preservation.");return 0;
}
