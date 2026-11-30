"""Check Current Time Service parsing against known dates and offsets."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import subprocess

out = TEST_TEMP / 'cts-test'
out.mkdir(parents=True, exist_ok=True)
(out / 'check.c').write_text(r'''
#include "cts_time.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 int64_t ms;
 const uint8_t t[]={0xEA,0x07,11,30,14,5,9,3,128,0};                 /* 2026-11-30 14:05:09.5 */
 assert(cts_local_ms(t,sizeof t,&ms)&&ms==1796047509000LL+500);
 const uint8_t leap[]={0xE8,0x07,2,29,0,0,0,1};
 assert(cts_local_ms(leap,sizeof leap,&ms)&&ms==1709164800000LL);
 const uint8_t bad[]={0xEA,0x07,13,1,0,0,0};assert(!cts_local_ms(bad,sizeof bad,&ms));
 assert(!cts_local_ms(t,6,&ms));
 const uint8_t shanghai[]={32,0},newyork_dst[]={(uint8_t)-20,4},india[]={22,255},unknown[]={0x80,0},odd_dst[]={0,3};
 assert(cts_zone_minutes(shanghai,2)==480&&cts_zone_minutes(newyork_dst,2)==-240&&cts_zone_minutes(india,2)==330);
 assert(cts_zone_minutes(unknown,2)==INT_MIN&&cts_zone_minutes(odd_dst,2)==INT_MIN&&cts_zone_minutes(shanghai,1)==INT_MIN);
 puts("PASS: CTS local time, leap day, range checks and time zone offsets");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP), ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', '-I', str(ROOT / 'ui'), str(out / 'check.c'), '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe)], check=True)
