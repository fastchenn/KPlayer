#include <unistd.h>
#include "Stream.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t value(int64_t i) { return (i*37+(i>>11)+(i>>23))&255; }
int main(void) {
    const int64_t total=80*KPB+451,quota=512*KPB;
    assert(kpValidRange(0,KPB,0,65535,total));
    assert(!kpValidRange(1,KPB,0,65535,total));
    assert(!kpValidRange(0,KPB,0,KPB,total));
    assert(!kpValidRange(0,KPB,0,1,1));
    assert(kpEndBlock(10,total,0,quota,false)==15);
    assert(kpEndBlock(10,total,4*KPB,quota,true)==14);
    assert(kpEndBlock(10,total,0,64*KPB,true)==42);
    assert(kpEndBlock(80,total,0,quota,true)==81);
    int64_t pos=0;
    uint8_t *block=malloc(KPB),buf[8192];
    size_t prefix=0;
    int requests=0;
    char path[]=".kp-test-XXXXXX"; int fd=mkstemp(path);
    assert(fd>=0); unlink(path); FILE *disk=fdopen(fd,"w+b");
    assert(block && disk);
    while (pos<total) {
        int64_t end=kpEndBlock(pos/KPB,total,0,quota,true);
        int64_t limit=kpBatchLimit(pos/KPB,end,total);
        ++requests;
        assert(kpValidRange(pos,limit-pos,pos,limit-1,total));
        while (pos<limit) {
            size_t incoming=pos==0?4096:1+rand()%131072;
            if (pos+incoming>limit) incoming=limit-pos;
            while (incoming) {
                size_t len=total-pos+prefix>KPB?KPB:total-pos+prefix;
                size_t n=kpChunk(prefix,len,incoming);
                assert(n>0 && prefix+n<=len && n<=incoming);
                for (size_t i=0;i<n;i++) block[prefix+i]=value(pos+i);
                size_t got=kpSlice(prefix,prefix+n,buf,sizeof(buf),block);
                assert(got==(n>sizeof(buf)?sizeof(buf):n));
                if (!pos) assert(got==4096 && got<KPB);
                assert(!memcmp(buf,block+prefix,got));
                assert(!kpSlice(prefix+n,prefix+n,buf,sizeof(buf),block));
                prefix+=n; pos+=n; incoming-=n;
                if (prefix==len) {
                    assert(fwrite(block,1,prefix,disk)==prefix); prefix=0;
                }
            }
        }
    }
    assert(!prefix && requests==3 && ftell(disk)==total);
    for (int i=0;i<500;i++) {
        int64_t at=rand()%(total-sizeof(buf));
        assert(!fseek(disk,at,SEEK_SET));
        assert(fread(buf,1,sizeof(buf),disk)==sizeof(buf));
        for (size_t j=0;j<sizeof(buf);j++) assert(buf[j]==value(at+j));
    }
    fclose(disk); free(block);
    puts("PASS: progressive 4 KiB read, 81 blocks in 3 planned ranges, 500 disk seeks, limits and malformed ranges");
}
