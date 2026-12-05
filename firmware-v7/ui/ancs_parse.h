#ifndef CABADGE_ANCS_PARSE_H
#define CABADGE_ANCS_PARSE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Apple Notification Center Service: Get Notification Attributes asks for the app, title and message. */
enum { ANCS_APP_BYTES=64, ANCS_TITLE_BYTES=48, ANCS_MESSAGE_BYTES=120 };
enum { ANCS_ADDED=0, ANCS_PRE_EXISTING=4 };
typedef struct {char app[ANCS_APP_BYTES+1],title[ANCS_TITLE_BYTES+1],message[ANCS_MESSAGE_BYTES+1];uint8_t category;} ancs_notice_t;
/* The app identifier has no length limit in the request; longer ones are kept only as far as they fit. */
typedef struct {uint32_t uid;uint16_t n;uint8_t data[5+3+2*ANCS_APP_BYTES+3+ANCS_TITLE_BYTES+3+ANCS_MESSAGE_BYTES];} ancs_reply_t;

static inline uint32_t ancs_u32(const uint8_t *p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static inline size_t ancs_request(uint8_t out[12],uint32_t uid){
    const uint8_t r[]={0,(uint8_t)uid,(uint8_t)(uid>>8),(uint8_t)(uid>>16),(uint8_t)(uid>>24),0,1,ANCS_TITLE_BYTES,0,3,ANCS_MESSAGE_BYTES,0};
    memcpy(out,r,sizeof r);return sizeof r;
}
/* One line of valid UTF-8; control characters become spaces. iOS truncates attributes by bytes, so a cut-off last character is dropped. */
static inline size_t ancs_utf8(char *out,size_t size,const uint8_t *p,size_t n){
    size_t o=0;if(!size)return 0;
    for(size_t i=0;i<n;){
        uint8_t c=p[i];size_t len=c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:(c>>3)==30?4:0;
        bool ok=len&&i+len<=n;
        for(size_t k=1;ok&&k<len;k++)ok=(p[i+k]&0xC0)==0x80;
        if(!ok){i++;continue;}
        if(o+len>=size)break;
        if(c<0x20){if(o&&out[o-1]!=' ')out[o++]=' ';}
        else {memcpy(out+o,p+i,len);o+=len;}
        i+=len;
    }
    while(o&&out[o-1]==' ')o--;
    out[o]=0;return o;
}
/* 1: the reply is complete; 0: fragments are still missing; -1: it cannot complete. */
static inline int ancs_feed(ancs_reply_t *r,const uint8_t *p,size_t n,ancs_notice_t *out){
    if(r->n+n>sizeof r->data)return -1;
    memcpy(r->data+r->n,p,n);r->n+=n;
    if(r->n<5)return 0;
    const uint8_t *d=r->data;
    if(d[0]!=0||ancs_u32(d+1)!=r->uid)return -1;
    int found=0;
    for(size_t i=5;i+3<=r->n;){
        size_t len=d[i+1]|d[i+2]<<8;if(i+3+len>r->n)return 0;
        if(d[i]==0){ancs_utf8(out->app,sizeof out->app,d+i+3,len);found|=1;}
        else if(d[i]==1){ancs_utf8(out->title,sizeof out->title,d+i+3,len);found|=2;}
        else if(d[i]==3){ancs_utf8(out->message,sizeof out->message,d+i+3,len);found|=4;}
        i+=3+len;
    }
    return found==7;
}
#endif
