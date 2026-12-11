"""Check the rubber-band mapping used past drag edges."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import re
import subprocess

source = (ROOT / 'ui/badge_ui.c').read_text(encoding='utf-8')
rubber = re.search(r'static float rubber\(float x,float a,float b\)\{.*?\n\}', source, re.S).group(0)
out = TEST_TEMP / 'rubber-test'
out.mkdir(parents=True, exist_ok=True)
(out / 'check.c').write_text(r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
''' + rubber + r'''
int main(void){
 assert(rubber(.3f,0,1)==.3f&&rubber(0,0,1)==0&&rubber(1,0,1)==1);          /* inside: untouched */
 float last=1;for(float x=1;x<4;x+=.01f){float y=rubber(x,0,1);assert(y>=last&&y<1+1);last=y;} /* monotonic, bounded */
 assert(fabsf(rubber(1.5f,0,1)-1.2157f)<1e-3f);                               /* half a screen past: about a fifth */
 assert(fabsf(rubber(-.5f,0,1)+rubber(1.5f,0,1)-1)<1e-5f);                    /* symmetric at both edges */
 assert(rubber(100,0,1)<1.999f);                                              /* never beyond one screen */
 assert(fabsf(rubber(-1.2f,-1,0)+1.1f)<0.01f);                                /* drawer range */
 puts("PASS: rubber band leaves the range alone, resists monotonically, is symmetric and bounded");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP), ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', str(out / 'check.c'), '-lm', '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe)], check=True)
