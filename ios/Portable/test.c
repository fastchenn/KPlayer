#include "Timeline.h"
#include <assert.h>
#include <stdio.h>
static int disk(void *ctx,int64_t pos,uint8_t *out,int n) {
    FILE *f=ctx;
    assert(fseeko(f,pos,SEEK_SET)==0);
    return fread(out,1,n,f);
}
int main(int argc,char **argv) {
    assert(argc==3);
    for (int i=1;i<=2;i++) {
        FILE *file=fopen(argv[i],"rb"); assert(file);
        fseeko(file,0,SEEK_END);
        KPInput input={file,ftello(file),0,32*1024*1024,disk};
        KPIndex idx=kpBuildIndex(&input,i==2);
        fprintf(stderr,"%s: %d indexed ranges, file size %lld\n",argv[i],idx.count,(long long)input.size);
        assert(idx.count>=5);
        int blocks=(input.size+4095)/4096;
        uint32_t *missing=calloc(blocks+1,sizeof(uint32_t));
        for (int j=0;j<idx.count;j++) {
            KPInterval x=idx.items[j];
            assert(x.from>=0 && x.to>x.from && x.to<14 && x.limit<=input.size);
            assert(kpCovered(x,missing,blocks,4096));
        }
        for (int cut=0;cut<blocks;cut++) {
            for (int b=0;b<=blocks;b++) missing[b]=b>cut?1:0;
            for (int j=0;j<idx.count;j++) {
                KPInterval x=idx.items[j];
                assert(kpCovered(x,missing,blocks,4096)==(x.limit<=4096*cut || x.first>=4096*(cut+1)));
            }
        }
        free(missing); free(idx.items); fclose(file);
    }
    puts("PASS: MP4 sample tables, Matroska cues, missing and evicted blocks");
}
