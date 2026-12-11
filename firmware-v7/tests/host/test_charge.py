"""Check the inferred charge-state policy and its CHG_ALLOW safety cut-offs."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import subprocess

out = TEST_TEMP / 'charge-test'
out.mkdir(parents=True, exist_ok=True)
(out / 'check.c').write_text(r'''
#include "charge_policy.h"
#include <assert.h>
#include <stdio.h>
static badge_charge_t c;
static uint32_t t;
static bool step(int mv,int temp){t+=2000;return badge_charge_sample(&c,mv,temp,t);}
static void probe(int on,int off,int temp){
 while(step(on,temp));
 assert(c.probing);
 assert(step(off,temp)&&!c.probing);
}
int main(void){
 assert(step(3800,40)&&c.state==CHARGE_UNKNOWN);
 probe(3900,3780,40);assert(c.state==CHARGE_UNKNOWN); /* one probe is not enough */
 probe(3900,3780,40);assert(c.state==CHARGE_ACTIVE&&c.delta_mv==120);
 probe(3900,3890,40);assert(c.state==CHARGE_ACTIVE); /* single load step keeps state */
 probe(3900,3890,40);assert(c.state==CHARGE_IDLE);
 probe(4180,4170,40);probe(4180,4170,40);assert(c.state==CHARGE_FULL);
 uint32_t before=t;probe(4180,4170,40);assert(t-before>=CHARGE_FULL_PROBE_MS);
 assert(!step(4200,CHARGE_HOT_C)&&c.state==CHARGE_PAUSED&&c.reason==CHARGE_PAUSE_TEMPERATURE);
 assert(!step(4200,CHARGE_COOL_C)&&c.state==CHARGE_PAUSED);
 assert(step(4200,CHARGE_COOL_C-1)&&c.state==CHARGE_UNKNOWN);
 assert(!step(CHARGE_OVER_MV,40)&&c.reason==CHARGE_PAUSE_VOLTAGE);
 assert(!step(4200,40)&&c.state==CHARGE_PAUSED);
 assert(step(4000,40)&&c.state==CHARGE_UNKNOWN);
 probe(3700,-1,40);assert(c.state==CHARGE_UNKNOWN); /* invalid ADC sample */
 c=(badge_charge_t){0};t=UINT32_MAX-30000;
 probe(3900,3700,40);probe(3900,3700,40);assert(c.state==CHARGE_ACTIVE); /* tick wrap */
 uint32_t start=c.active_since;
 while((uint32_t)(t-start)<CHARGE_TIMEOUT_MS-2000)step(c.probing?3850:3950,40);
 assert(c.state!=CHARGE_PAUSED);
 step(c.probing?3850:3950,40);assert(c.state==CHARGE_PAUSED&&c.reason==CHARGE_PAUSE_TIMER);
 for(int i=0;i<100;i++)assert(!step(3900,40));
 puts("PASS: two-probe charging/idle/full, hot and over-voltage pause with hysteresis, invalid ADC, timeout latch, tick wrap");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP),
           ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', '-I' + str(ROOT / 'ui'), str(out / 'check.c'), '-o', str(exe)],
               env=env, check=True)
subprocess.run([str(exe)], check=True)
