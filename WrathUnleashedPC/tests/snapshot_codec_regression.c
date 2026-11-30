#include <stdio.h>
#include <string.h>
#include "../src/pc_snapshot_codec.h"
static uint32_t rng=17;
static uint32_t random_word(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
int main(void){
    uint32_t previous[4096],current[4096],decoded[4096];unsigned char bytes[4096*5];
    for(unsigned trial=0;trial<10000;trial++){
        unsigned n=1+random_word()%4096;
        for(unsigned i=0;i<n;i++){previous[i]=random_word();current[i]=previous[i];if(trial%5==0||random_word()%4==0)current[i]^=random_word()>>(trial%4*8);}
        memcpy(decoded,previous,n*4);unsigned size=wrath_snapshot_encode(current,previous,n,bytes,sizeof bytes);
        if(!size||!wrath_snapshot_decode(decoded,n,bytes,size)||memcmp(current,decoded,n*4))return 1;
        memcpy(decoded,previous,n*4);if(wrath_snapshot_decode(decoded,n,bytes,size-1))return 2;
        if(wrath_snapshot_encode(current,previous,n,bytes,size-1))return 3;
    }
    unsigned char invalid[][5]={{0},{16},{127},{255},{15,1,2,3,4}};
    for(unsigned i=0;i<4;i++)if(wrath_snapshot_decode(decoded,1,invalid[i],1))return 4;
    if(wrath_snapshot_decode(decoded,1,invalid[4],4))return 5;
    puts("PASS 10000 exact snapshot round trips, truncated packets, bounds and malformed masks");return 0;
}
