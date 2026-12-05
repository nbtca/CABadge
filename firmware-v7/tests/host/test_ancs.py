"""Check ANCS request encoding, notification attribute reassembly and app styles."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import subprocess

out = TEST_TEMP / 'ancs-test'
out.mkdir(parents=True, exist_ok=True)
(out / 'check.c').write_text(r'''
#include "ancs_parse.h"
#include "notification_style.h"
#include <assert.h>
#include <stdio.h>
static int feed_all(ancs_reply_t *r,const uint8_t *p,size_t n,size_t chunk,ancs_notice_t *o){
 int rc=0;for(size_t i=0;i<n;i+=chunk){size_t k=n-i<chunk?n-i:chunk;rc=ancs_feed(r,p+i,k,o);if(rc)return rc;}return rc;
}
int main(void){
 uint8_t req[12];assert(ancs_request(req,0x04030201)==12);
 const uint8_t want[]={0,1,2,3,4,0,1,48,0,3,120,0};for(int i=0;i<12;i++)assert(req[i]==want[i]);
 ancs_notice_t o;
 const uint8_t reply[]={0,7,0,0,0, 0,15,0,'c','o','m','.','t','e','n','c','e','n','t','.','x','i','n',
  1,6,0,0xE5,0xBE,0xAE,0xE4,0xBF,0xA1, 3,9,0,'h','i','\n','t','h','e','r','e',' '};
 ancs_reply_t r={.uid=7};assert(feed_all(&r,reply,sizeof reply,sizeof reply,&o)==1);
 assert(!strcmp(o.app,"com.tencent.xin")&&!strcmp(o.title,"\xE5\xBE\xAE\xE4\xBF\xA1")&&!strcmp(o.message,"hi there"));
 for(size_t chunk=1;chunk<sizeof reply;chunk++){ancs_reply_t f={.uid=7};ancs_notice_t c;assert(feed_all(&f,reply,sizeof reply,chunk,&c)==1);assert(!strcmp(c.message,"hi there"));}
 const uint8_t cut[]={0,7,0,0,0, 0,0,0, 1,4,0,'A',0xE5,0xBE,0xAE, 3,0,0};
 ancs_reply_t c={.uid=7};assert(ancs_feed(&c,cut,sizeof cut,&o)==1&&!strcmp(o.title,"A\xE5\xBE\xAE")&&!o.message[0]&&!o.app[0]);
 const uint8_t torn[]={0,7,0,0,0, 0,0,0, 1,3,0,'A',0xE5,0xBE, 3,0,0};
 ancs_reply_t d={.uid=7};assert(ancs_feed(&d,torn,sizeof torn,&o)==1&&!strcmp(o.title,"A"));
 const uint8_t no_app[]={0,7,0,0,0, 1,1,0,'A', 3,1,0,'B'};
 ancs_reply_t e={.uid=7};assert(ancs_feed(&e,no_app,sizeof no_app,&o)==0);
 ancs_reply_t w={.uid=8};assert(ancs_feed(&w,reply,sizeof reply,&o)==-1);
 ancs_reply_t p={.uid=7};assert(ancs_feed(&p,reply,10,&o)==0);
 uint8_t big[sizeof p.data+1]={0};ancs_reply_t q={.uid=0};assert(ancs_feed(&q,big,sizeof big,&o)==-1);
 char small[4];assert(ancs_utf8(small,sizeof small,(const uint8_t*)"\xE5\xBE\xAE\xE4\xBF\xA1",6)==3);
 notification_style_t s1=notification_style("com.tencent.xin",4),s2=notification_style("x.y",6),s3=notification_style("",99);
 assert(!strcmp(s1.name,"\xE5\xBE\xAE\xE4\xBF\xA1")&&s1.color==0x07C160&&s2.color==0x1A8CFF&&s3.color==0x8E8E93);
 assert(notification_initial_bytes("\xE5\xBE\xAE\xE4\xBF\xA1")==3&&notification_initial_bytes("QQ")==1&&notification_initial_bytes("")==0);
 puts("PASS: ANCS request, fragment reassembly, UTF-8 truncation, bounds and app styles");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP), ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', '-fsanitize=undefined', '-I', str(ROOT / 'ui'), str(out / 'check.c'), '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe)], check=True)
