#import <CommonCrypto/CommonDigest.h>
#import <sys/stat.h>
#import "Timeline.h"
#import <mpv/client.h>
#import <mpv/stream_cb.h>
#define KPB (2LL*1024*1024)
#define KPG (1024LL*1024*1024)
static NSString *kpDigest(NSString *s) {
    NSData *d=[s dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char v[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(d.bytes,(CC_LONG)d.length,v);
    NSMutableString *hex=[NSMutableString string];
    for (int i=0;i<CC_SHA256_DIGEST_LENGTH;i++) [hex appendFormat:@"%02x",v[i]];
    return hex;
}
static NSString *kpRoot(void) {
    return [NSSearchPathForDirectoriesInDomains(NSCachesDirectory,NSUserDomainMask,YES).firstObject stringByAppendingPathComponent:@"KPlayer2"];
}
static long long kpQuota(void) { return ([defaults() integerForKey:@"capacity"]?:5)*KPG; }
static long long kpWindow(void) { return [defaults() integerForKey:@"window"]*KPG; }

// Serialize commits across playback, prefetch and the index worker. Files are
// immutable once complete. A partial transfer only ever has a .part suffix.
@interface BlockStore : NSObject
@property(nonatomic,strong) NSMutableDictionary<NSString *,NSNumber *> *lengths;
@property(nonatomic,strong) NSMutableOrderedSet<NSString *> *oldest;
@property(nonatomic) long long bytes;
@end
@implementation BlockStore
+ (instancetype)shared {
    static BlockStore *one;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        one=[BlockStore new]; one.lengths=[NSMutableDictionary dictionary];
        one.oldest=[NSMutableOrderedSet orderedSet];
        NSMutableDictionary *dates=[NSMutableDictionary dictionary];
        NSDirectoryEnumerator *files=[NSFileManager.defaultManager enumeratorAtPath:kpRoot()];
        for (NSString *relative in files) {
            if (![relative.pathExtension isEqual:@"blk"] && ![relative.pathExtension isEqual:@"part"]) continue;
            NSString *p=[kpRoot() stringByAppendingPathComponent:relative];
            NSDictionary *attrs=files.fileAttributes;
            if (!attrs.fileSize) continue;
            one.lengths[p]=@(attrs.fileSize); one.bytes+=attrs.fileSize;
            dates[p]=attrs.fileModificationDate ?: NSDate.distantPast;
        }
        [one.oldest addObjectsFromArray:[dates keysSortedByValueUsingSelector:@selector(compare:)]];
    }); return one;
}
- (void)drop:(NSString *)p {
    if (!self.lengths[p]) return;
    if (![NSFileManager.defaultManager removeItemAtPath:p error:NULL] && [NSFileManager.defaultManager fileExistsAtPath:p]) return;
    self.bytes-=self.lengths[p].longLongValue; [self.lengths removeObjectForKey:p]; [self.oldest removeObject:p];
}
- (void)clearPrefix:(NSString *)prefix {
    @synchronized(self) {
        for (NSString *p in self.lengths.allKeys) if ([p hasPrefix:prefix]) [self drop:p];
        [NSFileManager.defaultManager removeItemAtPath:prefix error:NULL];
    }
}
- (void)trim {
    @synchronized(self) {
        while (self.bytes>kpQuota() && self.oldest.count) {
            long long before=self.bytes; [self drop:self.oldest.firstObject]; if (before==self.bytes) break;
        }
    }
}
- (void)touch:(NSString *)p {
    @synchronized(self) {
        if (self.lengths[p]) { [self.oldest removeObject:p]; [self.oldest addObject:p]; }
    }
}
- (BOOL)write:(NSData *)body path:(NSString *)p {
    @synchronized(self) {
        if (!body.length) return NO;
        if ([p.pathExtension isEqual:@"part"] && [NSFileManager.defaultManager fileExistsAtPath:[p.stringByDeletingPathExtension stringByAppendingPathExtension:@"blk"]]) return NO;
        if ([p.pathExtension isEqual:@"blk"]) [self drop:[p.stringByDeletingPathExtension stringByAppendingPathExtension:@"part"]];
        [self drop:p];
        while (self.bytes+(long long)body.length>kpQuota() && self.oldest.count) {
            long long before=self.bytes; [self drop:self.oldest.firstObject]; if (before==self.bytes) return NO;
        }
        [NSFileManager.defaultManager createDirectoryAtPath:p.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:NULL];
        if (![body writeToFile:p options:NSDataWritingAtomic|NSDataWritingFileProtectionCompleteUntilFirstUserAuthentication error:NULL]) return NO;
        self.bytes+=body.length; self.lengths[p]=@(body.length); [self.oldest addObject:p]; return YES;
    }
}
@end

@interface Source : NSObject {
    KPIndex _timeline;
}
@property(nonatomic,strong) NSURL *url,*root;
@property(nonatomic,copy) NSString *auth,*libraryID,*folder,*tag,*problem;
@property(nonatomic) long long total;
@property(atomic) BOOL stopped,stale;
@property(atomic) long long playBlock;
@property(nonatomic,strong) NSArray *stripes;
@property(nonatomic,strong) NSCache *memory;
@property(nonatomic,strong) NSMutableSet<Fetch *> *requests;
@property(nonatomic,strong) NSMutableIndexSet *required;
@property(nonatomic) BOOL persistent,offline;
@property(atomic,strong) NSArray<NSArray<NSNumber *> *> *bars;
@property(atomic) long long saved,received;
@property(atomic) BOOL updating;
@property(nonatomic,strong) NSArray<NSURL *> *siblings;
@property(nonatomic,strong) NSString *token;
@end
static int kpSourceRead(void *,int64_t,uint8_t *,int);
@implementation Source
- (instancetype)init {
    if ((self=[super init])) {
        NSMutableArray *locks=[NSMutableArray array];
        for (int i=0;i<97;i++) [locks addObject:[NSObject new]];
        _stripes=locks;
        _memory=[NSCache new]; _memory.totalCostLimit=12*KPB;
        _requests=[NSMutableSet set]; _required=[NSMutableIndexSet indexSet];
        _token=[NSString stringWithFormat:@"kplayer://%@",NSUUID.UUID.UUIDString];
    } return self;
}
- (void)dealloc { free(_timeline.items); }
- (void)stop {
    self.stopped=YES;
    @synchronized(self.requests) { for (Fetch *op in self.requests) [op.task cancel]; }
}
- (Fetch *)get:(NSURL *)url at:(long long)pos length:(NSUInteger)n {
    Fetch *op=[Fetch new];
    @synchronized(self.requests) { if (self.stopped) return nil; [self.requests addObject:op]; }
    [op fetch:url root:self.root auth:self.auth offset:pos bytes:n];
    @synchronized(self.requests) { self.received+=op.body.length; }
    @synchronized(self.requests) { [self.requests removeObject:op]; }
    return op;
}
- (NSString *)path:(long long)block {
    return [self.folder stringByAppendingPathComponent:[NSString stringWithFormat:@"%lld.blk",block]];
}
- (long long)length:(long long)b { return MIN(KPB,self.total-b*KPB); }
- (BOOL)exists:(long long)b {
    struct stat info;
    return stat([self path:b].fileSystemRepresentation,&info)==0 && info.st_size==[self length:b];
}
- (BOOL)prepare {
    NSString *base=[[kpRoot() stringByAppendingPathComponent:self.libraryID?:@"temporary"] stringByAppendingPathComponent:kpDigest(self.url.absoluteString)];
    NSString *info=[base stringByAppendingPathComponent:@"current.plist"];
    BOOL enabled=self.libraryID && ![defaults() boolForKey:@"noCache"];
    NSDictionary *old=enabled?[NSDictionary dictionaryWithContentsOfFile:info]:nil;
    Fetch *f=[self get:self.url at:0 length:1];
    if (self.stopped) return NO;
    if (f.ok) {
        self.total=f.total; self.tag=f.tag;
        self.persistent=enabled;
        // Without a validator reuse is limited to this session.
        NSString *version=kpDigest([NSString stringWithFormat:@"%@:%lld",f.tag.length?f.tag:NSUUID.UUID.UUIDString,f.total]);
        self.folder=[base stringByAppendingPathComponent:version];
        if (enabled) {
            if (old && ![version isEqual:old[@"version"]]) [[BlockStore shared] clearPrefix:base];
            [NSFileManager.defaultManager createDirectoryAtPath:self.folder withIntermediateDirectories:YES attributes:nil error:NULL];
            [@{@"size":@(f.total),@"version":version} writeToFile:info atomically:YES];
        }
    } else if (old && f.code==0 && [old[@"size"] longLongValue]>0 && [old[@"size"] longLongValue]<(1LL<<43)) {
        self.offline=YES; self.persistent=YES; self.total=[old[@"size"] longLongValue];
        self.folder=[base stringByAppendingPathComponent:old[@"version"]];
    } else { self.problem=f.code==401||f.code==403?@"连接授权已失效。":@"无法读取视频，请检查网络及服务器的 Range 支持。"; return NO; }
    [self.required addIndex:0];
    return YES;
}
- (NSData *)block:(long long)b {
    if (b<0) return nil;
    // Readers for the same block share the completed transfer. A seek to
    // another block need not wait behind an unrelated prefetch.
    @synchronized(self.stripes[b%self.stripes.count]) { return [self fetchBlock:b]; }
}
- (NSData *)fetchBlock:(long long)b {
    if (self.stopped || self.stale || b<0 || b*KPB>=self.total) return nil;
    NSData *found=[self.memory objectForKey:@(b)];
    if (found) return found;
    NSString *p=[self path:b];
    long long need=[self length:b];
    if (self.persistent) {
        NSData *disk=[NSData dataWithContentsOfFile:p];
        if (disk.length==need) {
            [[BlockStore shared] touch:p]; [self.memory setObject:disk forKey:@(b) cost:disk.length]; return disk;
        }
    }
    if (self.offline) return nil;
    NSString *part=[p.stringByDeletingPathExtension stringByAppendingPathExtension:@"part"];
    NSData *prefix=self.persistent?[NSData dataWithContentsOfFile:part]:nil;
    if (prefix.length>=need) prefix=nil;
    Fetch *op=[self get:self.url at:b*KPB+prefix.length length:need-prefix.length];
    if (!op.valid) return nil;
    if (op.total!=self.total || (self.tag.length && ![self.tag isEqual:op.tag])) {
        self.stale=YES; self.problem=@"服务器上的文件已改变，请重新打开。"; return nil;
    }
    NSMutableData *bytes=prefix.mutableCopy ?: [NSMutableData data];
    [bytes appendData:op.body];
    if (!op.ok || bytes.length!=need) {
        if (self.persistent && bytes.length<need && bytes.length>prefix.length) [[BlockStore shared] write:bytes path:part];
        return nil;
    }
    if (self.persistent && !self.stopped) {
        BlockStore *store=[BlockStore shared];
        if (store.bytes+need>kpQuota()) {
            @synchronized(self) {
                [store touch:[self path:0]];
                if (_timeline.count) for (NSUInteger i=self.required.firstIndex;i!=NSNotFound;i=[self.required indexGreaterThanIndex:i])
                    [store touch:[self path:i]];
            }
        }
        [store write:bytes path:p];
    }
    [self.memory setObject:bytes forKey:@(b) cost:bytes.length];
    return bytes;
}
- (void)warm {
    if (!self.persistent || self.offline) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        long long cursor=-1,previous=-1;
        while (!self.stopped && !self.stale) @autoreleasepool {
            long long start=self.playBlock;
            if (cursor<start || llabs(start-previous)>2) cursor=start;
            previous=start;
            long long quota=kpQuota()/KPB;
            long long available=self.total<=kpQuota()?quota:MAX(1,quota-32);
            long long ahead=kpWindow()?MIN(kpWindow()/KPB,available):available;
            if (cursor<0) cursor=start;
            if (cursor*KPB>=self.total || cursor>=start+ahead) { [NSThread sleepForTimeInterval:0.5]; continue; }
            if ([self exists:cursor] || [self block:cursor]) cursor++;
            else [NSThread sleepForTimeInterval:2];
        }
    });
}
- (void)index {
    if (!self.persistent) return;
    NSString *ext=self.url.pathExtension.lowercaseString;
    BOOL mkv=[@[@"mkv",@"webm"] containsObject:ext];
    if (!mkv && ![@[@"mp4",@"mov",@"m4v"] containsObject:ext]) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        KPInput input={(__bridge void *)self,self.total,0,32*1024*1024,kpSourceRead};
        KPIndex result=kpBuildIndex(&input,mkv);
        @synchronized(self) { self->_timeline=result; }
    });
}
- (void)snapshot {
    if (self.updating || !self.persistent || self.stopped) return;
    self.updating=YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        int count=(int)((self.total+KPB-1)/KPB);
        uint32_t *missing=calloc(count+1,sizeof(uint32_t));
        if (!missing) { self.updating=NO; return; }
        long long saved=0;
        NSMutableArray *bars=[NSMutableArray array];
        NSMutableIndexSet *present=[NSMutableIndexSet indexSet];
        for (NSString *p in [NSFileManager.defaultManager contentsOfDirectoryAtPath:self.folder error:NULL]) {
            if (![p.pathExtension isEqual:@"blk"]) continue;
            long long n=p.longLongValue;
            if (n>=0 && n<count && [self exists:n]) [present addIndex:n];
        }
        for (int i=0;i<count;i++) {
            BOOL have=[present containsIndex:i];
            if (have) saved+=[self length:i];
            missing[i+1]=missing[i]+!have;
        }
        @synchronized(self) {
            BOOL ready=self->_timeline.count>0;
            if (ready) for (NSUInteger i=self.required.firstIndex;i!=NSNotFound;i=[self.required indexGreaterThanIndex:i]) {
                if (![present containsIndex:i]) { ready=NO; break; }
            }
            if (ready) for (int j=0;j<self->_timeline.count;j++) {
                KPInterval x=self->_timeline.items[j];
                if (!kpCovered(x,missing,count,KPB)) continue;
                NSArray *last=bars.lastObject;
                if (last && [last[1] doubleValue]>=x.from-0.001) bars[bars.count-1]=@[last[0],@(x.to)];
                else [bars addObject:@[@(x.from),@(x.to)]];
            }
        }
        free(missing); self.saved=saved; self.bars=bars; self.updating=NO;
    });
}
@end

static int kpSourceRead(void *ctx,int64_t pos,uint8_t *out,int count) {
    @autoreleasepool {
        Source *source=(__bridge Source *)ctx;
        long long block=pos/KPB, offset=pos%KPB;
        NSData *d=[source block:block];
        if (d.length<=offset) return -1;
        int n=(int)MIN(count,d.length-offset);
        [source.required addIndex:block];
        memcpy(out,(const uint8_t *)d.bytes+offset,n); return n;
    }
}
@interface KPReader : NSObject
@property(nonatomic,strong) Source *source;
@property(nonatomic) int64_t position;
@property(atomic) BOOL cancelled;
@end
@implementation KPReader
@end
static int64_t kpReadMedia(void *cookie,char *out,uint64_t size) {
    @autoreleasepool {
        KPReader *r=(__bridge KPReader *)cookie; Source *s=r.source;
        if (r.cancelled || s.stopped) return -1;
        if (r.position>=s.total) return 0;
        long long b=r.position/KPB,off=r.position%KPB;
        NSData *bytes=[s block:b];
        if (r.cancelled || bytes.length<=off) return -1;
        size_t n=MIN(size,bytes.length-off);
        memcpy(out,(const char *)bytes.bytes+off,n);
        s.playBlock=b; r.position+=n; return n;
    }
}
static int64_t kpSeekMedia(void *cookie,int64_t pos) {
    KPReader *r=(__bridge KPReader *)cookie;
    if (pos<0 || pos>r.source.total) return -1;
    r.position=pos; return pos;
}
static int64_t kpSizeMedia(void *cookie) { return ((__bridge KPReader *)cookie).source.total; }
static void kpCancelMedia(void *cookie) { ((__bridge KPReader *)cookie).cancelled=YES; }
static void kpCloseMedia(void *cookie) { (void)CFBridgingRelease(cookie); }
static int kpOpenMedia(void *ctx,char *url,mpv_stream_cb_info *info) {
    @autoreleasepool {
        Source *s=(__bridge Source *)ctx;
        if (s.stopped || !s.token || strcmp(s.token.UTF8String,url)!=0) return MPV_ERROR_LOADING_FAILED;
        KPReader *r=[KPReader new]; r.source=s;
        info->cookie=(__bridge_retained void *)r;
        info->read_fn=kpReadMedia; info->seek_fn=kpSeekMedia; info->size_fn=kpSizeMedia;
        info->close_fn=kpCloseMedia; info->cancel_fn=kpCancelMedia;
        return 0;
    }
}
