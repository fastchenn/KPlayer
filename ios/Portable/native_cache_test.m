#define KP_CACHE_TEST 1
#import "Network.h"
#include <assert.h>
static NSUserDefaults *defaults(void) { return NSUserDefaults.standardUserDefaults; }
#import "Cache.h"

static const long long size=6*KPB+971;
static Source *openFilm(NSString *name,BOOL resume) {
    Source *s=[Source new]; s.libraryID=@"test";
    s.root=[NSURL URLWithString:NSProcessInfo.processInfo.environment[@"KP_BASE"]];
    s.url=[s.root URLByAppendingPathComponent:name];
    if (!resume) { s.siblings=@[s.url]; s.listedSize=size; s.versionHint=@"v1"; }
    assert([s prepare]); [s warm]; return s;
}
static long long getBytes(Source *s,long long pos) {
    unsigned char bytes[32768];
    long long len=[s readAt:pos into:(char *)bytes count:sizeof bytes cancelled:^BOOL{ return NO; }];
    if (len<1) NSLog(@"read error %@",s.problem);
    assert(len>0 && len<=sizeof bytes && pos+len<=size);
    for (int j=0;j<len;j++) assert(bytes[j]==(pos+j)%251);
    return len;
}
static void check(void) {
    assert(kpRoot().length>0);
    Source *s=openFilm(@"film",NO);
    long long pos=getBytes(s,0);
    assert(s.received<KPB);
    // Request the container header while the server is still withholding
    // the rest of the first block. The server asserts one request in total.
    NSData *header=[s indexBlock:0];
    assert(header.length==KPB && ((const unsigned char *)header.bytes)[1101]==1101%251);
    while (pos<size) @autoreleasepool { pos+=getBytes(s,pos); }
    for (int i=0;i<100 && ![s exists:6];i++) [NSThread sleepForTimeInterval:.02];
    assert([s exists:6] && !s.writeFailed && s.received==size);
    [s stop];
    s=openFilm(@"film",YES);
    assert(s.offline);
    for (long long b=6;b>=0;b--) getBytes(s,b*KPB+45);
    assert(s.diskRead==size && !s.received);
    [s stop];
    s=openFilm(@"film",NO);
    getBytes(s,2*KPB+201);
    assert(s.diskRead==KPB && !s.received); [s stop];
    s=openFilm(@"seek",NO);
    getBytes(s,0);
    getBytes(s,5*KPB+55);
    getBytes(s,0);
    [s stop];
    s=openFilm(@"short",NO);
    for (pos=0;pos<2*KPB+91;) @autoreleasepool { pos+=getBytes(s,pos); }
    [s stop];
    puts("PASS: NSURLSession progressive reads, disk-only reopen, directory cache hit, seek cancellation and capped 206");
}
int main(void) {
    @autoreleasepool {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
            @autoreleasepool { check(); exit(0); }
        });
        dispatch_main();
    }
}
