#include "tors/formats/png/png_decode.h"
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)
static void put32(uint8_t *p, uint32_t v) {
 p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v;
}
static size_t chunk(uint8_t *p,size_t n,const char *t,const uint8_t *d,uint32_t len) {
 uLong c; put32(p+n,len); memcpy(p+n+4,t,4); if(len) memcpy(p+n+8,d,len);
 c=crc32(0L,Z_NULL,0); c=crc32(c,(const Bytef *)t,4); if(len)c=crc32(c,d,len);
 put32(p+n+8+len,(uint32_t)c); return n+12+len;
}
static size_t fixture(uint8_t *p,uint8_t filter,const uint8_t rgb[3]) {
 uint8_t h[13]={0},raw[4],z[64]; uLongf zn=sizeof(z); size_t n=8;
 p[0]=0x89;p[1]='P';p[2]='N';p[3]='G';p[4]=13;p[5]=10;p[6]=26;p[7]=10;
 put32(h,1);put32(h+4,1);h[8]=8;h[9]=2;n=chunk(p,n,"IHDR",h,13);
 raw[0]=filter;raw[1]=rgb[0];raw[2]=rgb[1];raw[3]=rgb[2];
 if(compress2(z,&zn,raw,4,Z_BEST_COMPRESSION)!=Z_OK)return 0;
 n=chunk(p,n,"IDAT",z,(uint32_t)zn);return chunk(p,n,"IEND",NULL,0);
}
int main(void) {
 const uint8_t expected[3]={10,20,30}; uint8_t png[256],out[3]={0};
 size_t n,required=0; tors_png_decode_status s; tors_png_report info;
 n=fixture(png,0,expected);CHECK(n!=0);
 s=tors_png_decode_scanlines(png,n,NULL,0,&required,&info);
 CHECK(s==TORS_PNG_DECODE_OUTPUT_TOO_SMALL);CHECK(required==3);
 CHECK(info.width==1 && info.height==1);
 s=tors_png_decode_scanlines(png,n,out,sizeof(out),&required,&info);
 CHECK(s==TORS_PNG_DECODE_OK);CHECK(memcmp(out,expected,3)==0);
 { unsigned int f; for(f=0;f<=4;f++) {
   n=fixture(png,(uint8_t)f,expected);CHECK(n!=0);memset(out,0,3);
   s=tors_png_decode_scanlines(png,n,out,sizeof(out),&required,NULL);
   CHECK(s==TORS_PNG_DECODE_OK);CHECK(memcmp(out,expected,3)==0);
 }}
 puts("PNG scanline decoder tests passed");return 0;
}
