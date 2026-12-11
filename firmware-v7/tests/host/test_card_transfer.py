"""Check the BLE card upload: windowed acks, a lost write, repeats, and splitting token, tag and bundle."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import subprocess

out = TEST_TEMP / 'card-transfer-test'
out.mkdir(parents=True, exist_ok=True)
(out / 'check.c').write_text(r'''
#include "card_transfer.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t frame[260];
static size_t data(card_rx_t *rx,const uint8_t *src,uint32_t at,uint32_t n,uint8_t out[6]){
 frame[0]=CT_DATA;frame[1]=(uint8_t)at;frame[2]=(uint8_t)(at>>8);frame[3]=(uint8_t)(at>>16);frame[4]=(uint8_t)(at>>24);
 memcpy(frame+5,src+at,n);return ct_data(rx,frame,n+5,out);
}
int main(void){
 enum{N=40000,F=244};uint8_t *src=malloc(N),*dst=malloc(N),r[6];
 for(int i=0;i<N;i++)src[i]=(uint8_t)(i*7+i/251);
 card_rx_t rx={.buf=dst,.size=N,.crc=card_crc32(0,src,N)};
 int acks=0;uint32_t at=0;
 while(at<N){uint32_t n=N-at<F?N-at:F;size_t k=data(&rx,src,at,n,r);at+=n;
  if(k){assert(r[0]==CT_ACK&&r[1]==CT_OK&&ct_u32(r+2)==at);acks++;}}
 assert(rx.got==N&&rx.run==rx.crc&&!memcmp(src,dst,N)&&acks==10);
 /* A lost write: the next frame reports the gap once, later frames stay quiet, then the resend continues. */
 memset(dst,0,N);rx=(card_rx_t){.buf=dst,.size=N,.crc=card_crc32(0,src,N)};
 assert(!data(&rx,src,0,F,r));
 assert(data(&rx,src,2*F,F,r)==6&&r[0]==CT_GAP&&ct_u32(r+2)==F);
 assert(!data(&rx,src,3*F,F,r));
 assert(!data(&rx,src,0,F,r));
 assert(!data(&rx,src,F,F,r)&&rx.got==2*F&&!rx.gap);
 /* A frame running past the end counts as a gap, never a write out of bounds. */
 rx.got=N-10;rx.gap=false;rx.run=0;
 assert(data(&rx,src,N-10,10,r)==6&&r[0]==CT_ACK);
 rx.got=N-10;assert(ct_data(&rx,frame,5+F,r)==6&&r[0]==CT_GAP&&rx.got==N-10);
 card_rx_t none={0};assert(ct_data(&none,frame,10,r)==6&&r[0]==CT_DONE&&r[1]==CT_BAD);
 /* Payload split. */
 uint8_t p[200];size_t n=0;p[n++]=CT_TOKEN;for(int i=0;i<CT_TOKEN;i++)p[n++]="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOP-"[i];
 p[n++]=4;memcpy(p+n,"\"k1\"",4);n+=4;memcpy(p+n,"NBCD",4);n+=4;
 ct_payload_t s;assert(ct_split(p,n,&s)&&s.token_n==CT_TOKEN&&s.tag_n==4&&!memcmp(s.tag,"\"k1\"",4)&&s.bundle_n==4&&!memcmp(s.bundle,"NBCD",4));
 uint8_t bare[]={0,0,'N'};assert(ct_split(bare,3,&s)&&!s.token_n&&!s.tag_n&&s.bundle_n==1);
 p[5]='!';assert(!ct_split(p,n,&s));p[5]='a';
 uint8_t shorttok[]={5,'a','b','c','d','e',0,'N'};assert(!ct_split(shorttok,sizeof shorttok,&s));
 uint8_t longtag[]={0,200,'N'};assert(!ct_split(longtag,3,&s));
 uint8_t nobundle[]={0,0};assert(!ct_split(nobundle,2,&s));
 assert(card_crc32(0,(const uint8_t*)"123456789",9)==0xCBF43926u);
 puts("PASS: card upload windows, gaps, repeats, bounds and payload split");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP), ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', '-fsanitize=undefined', '-I', str(ROOT / 'ui'), str(out / 'check.c'), '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe)], check=True)
