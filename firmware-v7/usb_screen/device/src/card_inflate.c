#include "ui/card_bundle.h"
#define MINIZ_HEADER_FILE_ONLY
#include "pngle/miniz.c"
#include <stdlib.h>

/* tinfl_decompress_mem_to_mem puts the decompressor on the stack: 11056 bytes measured with
   -fstack-usage, which overflowed the 12 KB GUI task and boot-looped the badge. */
bool card_inflate(const uint8_t *in,size_t in_n,uint8_t *out,size_t out_n){
    tinfl_decompressor *r=malloc(sizeof(*r));if(!r)return false;
    tinfl_init(r);size_t got_in=in_n,got_out=out_n;
    tinfl_status status=tinfl_decompress(r,in,&got_in,out,out,&got_out,TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    free(r);return status==TINFL_STATUS_DONE&&got_out==out_n;
}
