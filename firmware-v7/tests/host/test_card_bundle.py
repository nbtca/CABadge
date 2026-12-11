"""Check member card bundle parsing, bounds and meta strings, and inflate a zlib layer with the firmware's miniz."""
from host_support import ROOT, BUILD_ROOT, TEST_TEMP, ZIG
import os
import struct
import subprocess
import zlib

out = TEST_TEMP / 'card-bundle-test'
out.mkdir(parents=True, exist_ok=True)


def bundle(layers, meta=b'{"v":1,"name":"\\u5f20\\"x\\\\","alias":"egger","sub":"tech"}'):
    head = b'NBCD' + struct.pack('<HHI', 1, len(layers), len(meta)) + meta
    body = b''
    for face, fmt, depth, w, h, x, y, raw in layers:
        z = zlib.compress(raw)
        head += struct.pack('<BBbBHHhhII', face, fmt, depth, 0, w, h, x, y, len(raw), len(z))
        body += z
    return head + body


rgb = bytes(range(256)) * (16 * 16 * 2 // 256)
good = bundle([(0, 1, 14, 16, 16, -16, -16, rgb), (1, 2, 0, 8, 4, 10, 20, b'\x7f' * 32), (0, 3, 5, 4, 4, 0, 0, b'\x01' * 48)])
(out / 'good.bin').write_bytes(good)
(out / 'trailing.bin').write_bytes(good + b'\0')
(out / 'short.bin').write_bytes(good[:-1])
(out / 'wrongsize.bin').write_bytes(bundle([(0, 1, 0, 16, 16, 0, 0, rgb[:-2])]))
(out / 'offscreen.bin').write_bytes(bundle([(0, 2, 0, 8, 4, 476, 0, b'\0' * 32)]))
(out / 'face.bin').write_bytes(bundle([(2, 2, 0, 8, 4, 0, 0, b'\0' * 32)]))
(out / 'expect.bin').write_bytes(rgb)
(out / 'check.c').write_text(r'''
#include "card_bundle.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *dir,const char *name,size_t *n){
 char path[512];snprintf(path,sizeof path,"%s/%s",dir,name);FILE *f=fopen(path,"rb");assert(f);
 fseek(f,0,SEEK_END);*n=(size_t)ftell(f);fseek(f,0,SEEK_SET);uint8_t *p=malloc(*n+1);assert(fread(p,1,*n,f)==*n);fclose(f);return p;
}
int main(int argc,char **argv){
 (void)argc;size_t n;card_bundle_t b;
 uint8_t *p=load(argv[1],"good.bin",&n);
 assert(card_parse(p,n,&b)&&b.count==3);
 assert(b.layers[0].format==CARD_RGB565&&b.layers[0].depth==14&&b.layers[0].x==-16&&b.layers[0].raw==512);
 assert(b.layers[1].face==CARD_BACK&&b.layers[1].format==CARD_A8&&b.layers[2].raw==48);
 size_t e;uint8_t *expect=load(argv[1],"expect.bin",&e),pixels[512];
 assert(card_inflate(p+b.layers[0].offset,b.layers[0].zipped,pixels,sizeof pixels)&&!memcmp(pixels,expect,e));
 assert(!card_inflate(p+b.layers[0].offset,b.layers[0].zipped,pixels,sizeof pixels-1));
 assert(!card_inflate(p+b.layers[0].offset,b.layers[0].zipped-1,pixels,sizeof pixels));
 char s[16];const char *meta=(const char*)p+b.meta;
 assert(card_meta_string(meta,b.meta_len,"alias",s,sizeof s)&&!strcmp(s,"egger"));
 assert(card_meta_string(meta,b.meta_len,"sub",s,3)&&!strcmp(s,"te"));
 assert(!card_meta_string(meta,b.meta_len,"missing",s,sizeof s));
 const char quoted[]="{\"name\":\"a\\\"b\\\\c\"}";assert(card_meta_string(quoted,sizeof quoted-1,"name",s,sizeof s)&&!strcmp(s,"a\"b\\c"));
 const char *bad[]={"trailing.bin","short.bin","wrongsize.bin","offscreen.bin","face.bin"};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){free(p);p=load(argv[1],bad[i],&n);assert(!card_parse(p,n,&b));}
 uint8_t tiny[12]="NBCD\1\0\0\0\0\0\0";assert(!card_parse(tiny,12,&b));
 puts("PASS: card bundle headers, bounds, meta strings and zlib layers");
}
''')
env = dict(os.environ, TEMP=str(TEST_TEMP), TMP=str(TEST_TEMP), ZIG_GLOBAL_CACHE_DIR=str(BUILD_ROOT / 'zig-cache'))
exe = out / 'check.exe'
# On x86 hosts miniz switches to unaligned word copies, which UBSan traps on; the Xtensa firmware never takes
# that path. Only the vendored miniz object skips the alignment check.
miniz = out / 'miniz.o'
subprocess.run([str(ZIG), 'cc', '-c', '-O2', '-fsanitize=undefined', '-fno-sanitize=alignment', str(ROOT / 'usb_screen/device/src/pngle/miniz.c'),
                '-o', str(miniz)], env=env, check=True)
subprocess.run([str(ZIG), 'cc', '-O2', '-UNDEBUG', '-fsanitize=undefined', '-I', str(ROOT / 'ui'), '-I', str(ROOT), str(out / 'check.c'),
                str(ROOT / 'usb_screen/device/src/card_inflate.c'), str(miniz), '-I', str(ROOT / 'usb_screen/device/src'), '-o', str(exe)], env=env, check=True)
subprocess.run([str(exe), str(out)], check=True)
