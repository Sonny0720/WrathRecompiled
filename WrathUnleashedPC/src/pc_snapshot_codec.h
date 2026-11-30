/* Lossless XOR byte masks and zero runs. No float quantization or dropped poses. */
#ifndef WRATH_SNAPSHOT_CODEC_H
#define WRATH_SNAPSHOT_CODEC_H
#include <stdint.h>
static unsigned wrath_snapshot_encode(const uint32_t *current,const uint32_t *previous,unsigned words,unsigned char *out,unsigned capacity){
    unsigned at=0,i=0;
    while(i<words){
        uint32_t delta=current[i]^previous[i];
        if(!delta){unsigned run=1;while(run<128&&i+run<words&&current[i+run]==previous[i+run])run++;
            if(at==capacity)return 0;out[at++]=(unsigned char)(0x80u|(run-1));i+=run;continue;}
        unsigned mask=0,n=0;for(unsigned b=0;b<4;b++)if((delta>>(b*8))&255u){mask|=1u<<b;n++;}
        if(capacity-at<1+n)return 0;out[at++]=(unsigned char)mask;
        for(unsigned b=0;b<4;b++)if(mask&(1u<<b))out[at++]=(unsigned char)(delta>>(b*8));i++;
    }
    return at;
}
static int wrath_snapshot_decode(uint32_t *previous,unsigned words,const unsigned char *in,unsigned bytes){
    unsigned at=0,i=0;
    while(at<bytes&&i<words){
        unsigned mask=in[at++];
        if(mask&128u){unsigned run=(mask&127u)+1;if(run>words-i)return 0;i+=run;continue;}
        if(!mask||mask>15)return 0;uint32_t delta=0;
        for(unsigned b=0;b<4;b++)if(mask&(1u<<b)){if(at==bytes)return 0;delta|=(uint32_t)in[at++]<<(b*8);}
        previous[i++]^=delta;
    }
    return at==bytes&&i==words;
}
#endif
