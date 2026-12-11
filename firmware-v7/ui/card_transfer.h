#ifndef CABADGE_CARD_TRANSFER_H
#define CABADGE_CARD_TRANSFER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Card upload over BLE from a phone browser. BEGIN gives the size and CRC; DATA frames carry their offset,
   so a write the stack dropped shows up as a gap. The badge acknowledges every 4 KB window and reports a gap
   at once, both with the next offset it expects; on a gap the phone resends from there (go-back-N).
   WHERE asks for that offset again, for a phone that heard nothing back. */
enum { CT_BEGIN=1, CT_DATA=2, CT_WHERE=3 };
enum { CT_ACK=1, CT_DONE=2, CT_GAP=3 };
enum { CT_OK=0, CT_BAD=1, CT_SIZE=2, CT_NOMEM=3, CT_CRC=4, CT_BUSY=5, CT_FLASH=6, CT_CARD=7, CT_LOCKED=8 };
enum { CT_WINDOW=4096, CT_TOKEN=43, CT_TAG=95 };

static inline uint32_t card_crc32(uint32_t crc,const uint8_t *p,size_t n){
    crc=~crc;while(n--){crc^=*p++;for(int k=0;k<8;k++)crc=crc>>1^(0xEDB88320u&-(crc&1));}return ~crc;
}
static inline uint32_t ct_u32(const uint8_t *p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static inline size_t ct_reply(uint8_t out[6],uint8_t kind,uint8_t status,uint32_t offset){
    out[0]=kind;out[1]=status;out[2]=(uint8_t)offset;out[3]=(uint8_t)(offset>>8);out[4]=(uint8_t)(offset>>16);out[5]=(uint8_t)(offset>>24);return 6;
}

/* run is the CRC so far, kept per frame so the host task never hashes the whole bundle at once. */
typedef struct {uint8_t *buf;uint32_t size,crc,run,got,acked;bool gap;} card_rx_t;
/* A DATA frame; returns the reply length, 0 when no reply is due. Frames before the expected offset are
   repeats and are dropped; one past it means a write was lost, which is reported once per gap. */
static inline size_t ct_data(card_rx_t *rx,const uint8_t *p,size_t n,uint8_t out[6]){
    if(!rx->buf||n<5)return ct_reply(out,CT_DONE,CT_BAD,0);
    uint32_t at=ct_u32(p+1),len=(uint32_t)n-5;
    if(at!=rx->got||len>rx->size-rx->got){
        if(at<rx->got||rx->gap)return 0;
        rx->gap=true;return ct_reply(out,CT_GAP,CT_OK,rx->got);
    }
    memcpy(rx->buf+at,p+5,len);rx->run=card_crc32(rx->run,p+5,len);rx->got+=len;rx->gap=false;
    if(rx->got==rx->size||rx->got-rx->acked>=CT_WINDOW){rx->acked=rx->got;return ct_reply(out,CT_ACK,CT_OK,rx->got);}
    return 0;
}
/* The received payload is [token length][token][tag length][tag][bundle]; the tag is the server's ETag. */
typedef struct {const char *token,*tag;size_t token_n,tag_n;const uint8_t *bundle;size_t bundle_n;} ct_payload_t;
static inline bool ct_split(const uint8_t *p,size_t n,ct_payload_t *out){
    if(n<2)return false;
    size_t t=p[0];
    if((t&&t!=CT_TOKEN)||1+t+1>n)return false;
    size_t g=p[1+t];
    if(g>CT_TAG||2+t+g>n)return false;
    *out=(ct_payload_t){.token=(const char*)p+1,.token_n=t,.tag=(const char*)p+2+t,.tag_n=g,.bundle=p+2+t+g,.bundle_n=n-2-t-g};
    for(size_t i=0;i<t;i++){char c=out->token[i];if(!(c=='-'||c=='_'||(c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')))return false;}
    return out->bundle_n>0;
}
#endif
