#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#define KPB (2LL*1024*1024)
#define KP_BATCH 32LL
// Plan a contiguous request without crossing an already cached block, the
// playback window, or EOF. Short 206 responses continue at the next byte.
static int64_t kpEndBlock(int64_t head,int64_t size,int64_t window,int64_t quota,bool persistent) {
    int64_t blocks=(size+KPB-1)/KPB;
    int64_t budget=persistent?quota/KPB:5;
    if (persistent && blocks>budget && budget>32) budget-=32;
    if (window>=KPB && window/KPB<budget) budget=window/KPB;
    if (budget<1) budget=1;
    return head+budget<blocks?head+budget:blocks;
}
static int64_t kpBatchLimit(int64_t block,int64_t endBlock,int64_t size) {
    if (endBlock>block+KP_BATCH) endBlock=block+KP_BATCH;
    return endBlock*KPB<size?endBlock*KPB:size;
}
static size_t kpSlice(int64_t offset,size_t available,void *out,uint64_t want,const void *base) {
    if (offset<0 || (uint64_t)offset>=available || !want) return 0;
    size_t n=available-offset;
    if (n>want) n=(size_t)want;
    memcpy(out,(const uint8_t *)base+offset,n);
    return n;
}
static size_t kpChunk(size_t prefix,size_t length,size_t incoming) {
    if (prefix>=length) return 0;
    return incoming<length-prefix?incoming:length-prefix;
}
static bool kpValidRange(int64_t offset,int64_t limit,int64_t a,int64_t b,int64_t n) {
    return offset>=0 && a==offset && b>=a && n>b && n<(1LL<<43) && b-a+1<=limit;
}
