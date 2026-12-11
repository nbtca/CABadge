#ifndef CABADGE_CARD_BUNDLE_H
#define CABADGE_CARD_BUNDLE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Member card bundle from card.nbtca.space: "NBCD", version 1, JSON meta, layer headers, zlib streams. */
enum { CARD_LAYERS=8, CARD_META=512, CARD_BUNDLE_MAX=3u*1024u*1024u };
enum { CARD_FRONT=0, CARD_BACK=1 };
enum { CARD_RGB565=1, CARD_A8=2, CARD_RGB565A8=3 };
typedef struct {uint8_t face,format;int8_t depth;uint16_t w,h;int16_t x,y;uint32_t raw,zipped,offset;} card_layer_t;
typedef struct {int count;size_t meta,meta_len;card_layer_t layers[CARD_LAYERS];} card_bundle_t;

static inline uint32_t card_raw_bytes(uint8_t format,uint32_t w,uint32_t h){
    uint32_t px=w*h;return format==CARD_RGB565?px*2:format==CARD_A8?px:format==CARD_RGB565A8?px*3:0;
}
/* Validates every header and offset against n; the streams themselves are checked when inflated. */
static inline bool card_parse(const uint8_t *p,size_t n,card_bundle_t *out){
    if(n<12||n>CARD_BUNDLE_MAX||memcmp(p,"NBCD",4)||(p[4]|p[5]<<8)!=1)return false;
    unsigned count=p[6]|p[7]<<8;uint32_t meta=p[8]|p[9]<<8|p[10]<<16|(uint32_t)p[11]<<24;
    if(!count||count>CARD_LAYERS||meta>CARD_META||12+meta+20u*count>n)return false;
    *out=(card_bundle_t){.count=(int)count,.meta=12,.meta_len=meta};
    size_t at=12+meta+20u*count;
    for(unsigned i=0;i<count;i++){
        const uint8_t *h=p+12+meta+20*i;card_layer_t *l=&out->layers[i];
        *l=(card_layer_t){.face=h[0],.format=h[1],.depth=(int8_t)h[2],.w=(uint16_t)(h[4]|h[5]<<8),.h=(uint16_t)(h[6]|h[7]<<8),
            .x=(int16_t)(h[8]|h[9]<<8),.y=(int16_t)(h[10]|h[11]<<8),
            .raw=h[12]|h[13]<<8|h[14]<<16|(uint32_t)h[15]<<24,.zipped=h[16]|h[17]<<8|h[18]<<16|(uint32_t)h[19]<<24,.offset=(uint32_t)at};
        if(l->face>CARD_BACK||!l->w||!l->h||l->w>480||l->h>480||l->x<-120||l->y<-120||l->x+l->w>480||l->y+l->h>480)return false;
        if(l->depth<-32||l->depth>32||!l->raw||l->raw!=card_raw_bytes(l->format,l->w,l->h)||!l->zipped||l->zipped>n-at)return false;
        at+=l->zipped;
    }
    return at==n;
}
/* Inflates one zlib layer into out. Defined beside miniz, which keeps its ~11 KB state on the heap. */
bool card_inflate(const uint8_t *in,size_t in_n,uint8_t *out,size_t out_n);
/* Copies the string value of "key" from the flat meta JSON; handles \" and \\ only, which is all the site emits. */
static inline bool card_meta_string(const char *json,size_t n,const char *key,char *out,size_t size){
    char pattern[24];size_t k=strlen(key);if(!size||k+3>=sizeof(pattern))return false;
    pattern[0]='"';memcpy(pattern+1,key,k);pattern[k+1]='"';pattern[k+2]=0;
    for(size_t i=0;i+k+2<=n;i++){
        if(memcmp(json+i,pattern,k+2))continue;
        size_t j=i+k+2;while(j<n&&(json[j]==' '||json[j]==':'))j++;
        if(j>=n||json[j]!='"')return false;
        size_t o=0;
        for(j++;j<n&&json[j]!='"';j++){
            char c=json[j];
            if(c=='\\'&&j+1<n){c=json[++j];if(c!='"'&&c!='\\')return false;}
            if(o+1>=size)break;
            out[o++]=c;
        }
        out[o]=0;return j<n;
    }
    return false;
}
#endif
