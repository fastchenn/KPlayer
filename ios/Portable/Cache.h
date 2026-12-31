#import <CommonCrypto/CommonDigest.h>
#import <sys/stat.h>
#ifndef KP_CACHE_TEST
#import "Timeline.h"
#import <mpv/client.h>
#import <mpv/stream_cb.h>
#else
typedef struct { void *items; int count; } KPIndex;
#endif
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
#ifdef KP_CACHE_TEST
    return NSProcessInfo.processInfo.environment[@"KP_TEST_ROOT"];
#else
    return [NSSearchPathForDirectoriesInDomains(NSCachesDirectory,NSUserDomainMask,YES).firstObject stringByAppendingPathComponent:@"KPlayer2"];
#endif
}
static long long kpQuota(void) { return ([defaults() integerForKey:@"capacity"]?:5)*KPG; }
static long long kpWindow(void) { return [defaults() integerForKey:@"window"]*KPG; }

// Serialize commits across playback, prefetch and the index worker. Files are
// immutable once complete. A partial transfer only ever has a .part suffix.
@interface BlockStore : NSObject
@property(nonatomic,strong) NSMutableDictionary<NSString *,NSNumber *> *lengths;
@property(nonatomic,strong) NSMutableOrderedSet<NSString *> *oldest;
@property(nonatomic) long long bytes;
@property(atomic) NSUInteger changes;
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
    self.changes++; self.bytes-=self.lengths[p].longLongValue; [self.lengths removeObjectForKey:p]; [self.oldest removeObject:p];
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
        self.changes++; self.bytes+=body.length; self.lengths[p]=@(body.length); [self.oldest addObject:p]; return YES;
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
@property(nonatomic) long long playBlock,cursor,demand,activeBlock,failedBlock,listedSize;
@property(nonatomic,strong) NSCondition *gate;
@property(nonatomic,strong) FetchPool *pool;
@property(nonatomic,strong) Fetch *transfer;
@property(nonatomic,strong) NSMutableData *live;
@property(nonatomic,strong) NSDictionary *manifest;
@property(nonatomic,copy) NSString *versionHint;
@property(nonatomic) BOOL unversioned;
@property(atomic) BOOL writeFailed;
@property(atomic) long long diskRead;
@property(nonatomic,strong) NSCache *memory;
@property(nonatomic,strong) NSMutableSet<Fetch *> *requests;
@property(nonatomic,strong) NSMutableIndexSet *required;
@property(nonatomic) BOOL persistent,offline;
@property(atomic,strong) NSArray<NSArray<NSNumber *> *> *bars;
@property(atomic) long long saved,received;
@property(atomic) BOOL updating;
@property(nonatomic) long long activeEnd;
@property(atomic) NSUInteger lastChanges;
@property(atomic) BOOL indexReady;
@property(nonatomic) BOOL measured;
@property(nonatomic,strong) NSArray<NSURL *> *siblings;
@property(nonatomic,strong) NSString *token;
@end
#ifndef KP_CACHE_TEST
static int kpSourceRead(void *,int64_t,uint8_t *,int);
#endif
@implementation Source
- (instancetype)init {
    if ((self=[super init])) {
        _gate=[NSCondition new]; _pool=[FetchPool new];
        _playBlock=_demand=_activeBlock=_failedBlock=-1;
        _memory=[NSCache new]; _memory.totalCostLimit=12*KPB;
        _requests=[NSMutableSet set]; _required=[NSMutableIndexSet indexSet];
        _token=[NSString stringWithFormat:@"kplayer://%@",NSUUID.UUID.UUIDString];
    } return self;
}
- (void)dealloc { [_pool close]; free(_timeline.items); }
- (void)stop {
    self.stopped=YES;
    [self.gate lock]; [self.transfer cancel]; [self.gate broadcast]; [self.gate unlock];
    [self.pool close];
    @synchronized(self.requests) { for (Fetch *op in self.requests) [op.task cancel]; }
}
- (Fetch *)get:(NSURL *)url at:(long long)pos length:(NSUInteger)n {
    Fetch *op=[Fetch new]; op.pool=self.pool;
    @synchronized(self.requests) { if (self.stopped) return nil; [self.requests addObject:op]; }
    [op fetch:url root:self.root auth:self.auth offset:pos bytes:n];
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
    long long prior=[old[@"size"] longLongValue];
    BOOL known=prior>0 && prior<(1LL<<43) && [old[@"version"] length]==64;
    // An explicit resume from history can play a complete local copy without
    // waiting on a network probe. Directory opens validate the listing first.
    if (known && !self.siblings && prior<=kpQuota()) {
        self.total=prior; self.folder=[base stringByAppendingPathComponent:old[@"version"]];
        BOOL complete=YES;
        for (long long b=0;b*KPB<prior;b++) {
            if (self.stopped) return NO;
            if (![self exists:b]) { complete=NO; break; }
        }
        if (complete) { self.offline=YES; self.persistent=YES; self.saved=prior; return YES; }
    }
    NSString *validator=nil;
    if (self.listedSize>0 && self.listedSize<(1LL<<43) && self.versionHint.length) {
        self.total=self.listedSize;
        validator=self.versionHint;
    } else {
        Fetch *f=[self get:self.url at:0 length:1];
        if (self.stopped) return NO;
        if (f.ok) {
            self.total=f.total; self.tag=f.tag; validator=f.tag;
            if (known && prior==f.total && f.tag.length && [old[@"http"] isEqual:f.tag]) validator=old[@"validator"]?:f.tag;
        } else if (known && f.code==0 && (!self.listedSize || self.listedSize==prior)) {
            self.offline=YES; self.persistent=YES; self.total=prior;
            self.folder=[base stringByAppendingPathComponent:old[@"version"]];
            [self.required addIndex:0]; return YES;
        } else {
            self.problem=f.code==401||f.code==403?@"连接授权已失效。":@"无法读取视频，请检查网络及服务器的 Range 支持。";
            return NO;
        }
    }
    self.persistent=enabled;
    self.unversioned=!validator.length;
    NSString *version=kpDigest([NSString stringWithFormat:@"%@:%lld",validator.length?validator:NSUUID.UUID.UUIDString,self.total]);
    self.folder=[base stringByAppendingPathComponent:version];
    if (enabled) {
        if (old && ![version isEqual:old[@"version"]]) [[BlockStore shared] clearPrefix:base];
        [NSFileManager.defaultManager createDirectoryAtPath:self.folder withIntermediateDirectories:YES attributes:nil error:NULL];
        if (known && !self.tag.length && [version isEqual:old[@"version"]]) self.tag=old[@"http"];
        self.manifest=@{@"size":@(self.total),@"version":version,@"validator":validator?:@""};
        [self saveManifest];
    }
    [self.required addIndex:0];
    return YES;
}
- (void)saveManifest {
    NSMutableDictionary *info=self.manifest.mutableCopy;
    if (self.tag.length) info[@"http"]=self.tag;
    NSString *p=[self.folder.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"current.plist"];
    if (![info writeToFile:p atomically:YES]) self.writeFailed=YES;
}
- (BOOL)check:(Fetch *)op {
    @synchronized(self) {
        if (self.stale || self.stopped) return NO;
        if (op.total!=self.total || (self.tag.length && ![self.tag isEqual:op.tag])) {
            self.stale=YES; self.problem=@"服务器上的文件已改变，请刷新目录再打开。"; return NO;
        }
        if (!self.tag.length && op.tag.length) {
            self.tag=op.tag;
            if (self.persistent) [self saveManifest];
        }
        return YES;
    }
}
- (NSData *)cached:(long long)b {
    NSData *found=[self.memory objectForKey:@(b)];
    if (found) return found;
    if (!self.persistent) return nil;
    NSString *path=[self path:b];
    NSData *data=[NSData dataWithContentsOfFile:path];
    if (data.length!=[self length:b]) return nil;
    [[BlockStore shared] touch:path];
    [self.memory setObject:data forKey:@(b) cost:data.length];
    self.diskRead+=data.length;
    return data;
}
- (NSString *)partial:(long long)b {
    return [[self path:b].stringByDeletingPathExtension stringByAppendingPathExtension:@"part"];
}
- (void)commit:(NSData *)bytes block:(long long)b {
    [self.memory setObject:bytes forKey:@(b) cost:bytes.length];
    if (!self.persistent || self.writeFailed) return;
    BlockStore *store=[BlockStore shared];
    BOOL trim;
    @synchronized(store) { trim=store.bytes+(long long)bytes.length>kpQuota(); }
    if (trim) {
        [store touch:[self path:0]];
        @synchronized(self) {
            if (_timeline.count) for (NSUInteger i=self.required.firstIndex;i!=NSNotFound;i=[self.required indexGreaterThanIndex:i])
                [store touch:[self path:i]];
        }
    }
    if (![store write:bytes path:[self path:b]]) self.writeFailed=YES;
}
// One writer for a contiguous run. Publish each slice to the demuxer first,
// then commit only complete immutable blocks. Never hold the reader lock on IO.
- (BOOL)feed:(NSData *)data from:(Fetch *)op {
    if (!op.count && ![self check:op]) return NO;
    self.received+=data.length;
    NSUInteger pos=0;
    while (pos<data.length) {
        [self.gate lock];
        if (self.stopped || op.cancelled || self.stale) { [self.gate unlock]; return NO; }
        long long b=self.activeBlock;
        NSUInteger length=[self length:b];
        NSUInteger n=kpChunk(self.live.length,length,data.length-pos);
        if (!n) { [self.gate unlock]; return NO; }
        [self.live appendBytes:(const uint8_t *)data.bytes+pos length:n]; pos+=n;
        NSData *complete=self.live.length==length?self.live:nil;
        if (complete) {
            [self.memory setObject:complete forKey:@(b) cost:length];
            self.activeBlock=b+1; self.live=[NSMutableData data];
        }
        [self.gate broadcast]; [self.gate unlock];
        if (complete) [self commit:complete block:b];
    }
    return YES;
}
- (long long)readAt:(long long)pos into:(char *)out count:(uint64_t)count cancelled:(BOOL (^)(void))cancelled {
    long long b=pos/KPB,off=pos%KPB;
    [self.gate lock];
    BOOL active=self.activeBlock==b && self.transfer!=nil;
    [self.gate unlock];
    NSData *found=active?nil:[self cached:b];
    [self.gate lock];
    long long old=self.playBlock;
    self.playBlock=b;
    if (old<0 || b<old || b>old+1) {
        self.cursor=b;
        if (self.transfer && b!=self.activeBlock && b+1!=self.activeBlock) [self.transfer cancel];
    }
    [self.gate signal];
    long long result=-1;
    while (!self.stopped && !self.stale && !cancelled()) {
        if (!found) found=[self.memory objectForKey:@(b)];
        NSData *data=found?:((self.activeBlock==b)?self.live:nil);
        size_t n=kpSlice(off,data.length,out,count,data.bytes);
        if (n) { result=n; break; }
        if (self.offline || self.failedBlock==b) {
            if (self.offline) self.problem=@"此位置尚未缓存，请联网后重试。";
            break;
        }
        self.demand=b;
        if (self.transfer && self.activeBlock!=b && self.activeBlock+1!=b) [self.transfer cancel];
        [self.gate signal];
        [self.gate waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:.2]];
    }
    self.demand=-1; [self.gate unlock];
    return result;
}
- (void)warm {
    if (self.offline) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{ [self pump]; });
}
- (void)pump {
    int failures=0;
    long long retryBlock=-1;
    while (!self.stopped && !self.stale) @autoreleasepool {
        [self.gate lock];
        long long start=self.playBlock;
        BOOL persist=self.persistent && !self.writeFailed;
        long long end=kpEndBlock(MAX(0,start),self.total,kpWindow(),kpQuota(),persist);
        long long b=self.demand>=0?self.demand:MAX(self.cursor,start);
        if (start<0 || b>=end || self.failedBlock==b) {
            [self.gate waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:.4]];
            [self.gate unlock]; continue;
        }
        if (self.activeBlock!=b) { self.live=nil; self.activeBlock=b; }
        [self.gate unlock];
        if ([self.memory objectForKey:@(b)] || (self.persistent && [self exists:b])) {
            [self.gate lock]; BOOL wanted=self.demand==b; [self.gate unlock];
            if (wanted && ![self cached:b]) {
                // An unreadable or concurrently evicted block needs a fresh transfer.
            } else {
                [self.gate lock];
                if (self.cursor<=b && self.playBlock==start) self.cursor=b+1;
                if (self.demand==b) self.demand=-1;
                [self.gate broadcast]; [self.gate unlock]; continue;
            }
        }
        long long limit=kpBatchLimit(b,end,self.total);
        for (long long i=b+1;i*KPB<limit;i++) {
            if ([self.memory objectForKey:@(i)] || (persist && ([self exists:i] ||
                [NSFileManager.defaultManager fileExistsAtPath:[self partial:i]]))) { limit=i*KPB; break; }
        }
        NSData *prefix=persist?[NSData dataWithContentsOfFile:[self partial:b]]:nil;
        if (prefix.length>=[self length:b]) prefix=nil;
        Fetch *op=[Fetch new]; op.pool=self.pool;
        [self.gate lock];
        if (self.stopped || (self.demand>=0 && self.demand!=b) || (self.playBlock!=start && self.cursor!=b)) {
            [self.gate unlock]; continue;
        }
        if (self.live.length<prefix.length) self.live=prefix.mutableCopy;
        if (!self.live) self.live=[NSMutableData data];
        long long offset=b*KPB+self.live.length;
        self.activeEnd=limit; self.transfer=op;
        [self.gate broadcast]; [self.gate unlock];
        op.receive=^BOOL(Fetch *f,NSData *chunk){ return [self feed:chunk from:f]; };
        [op fetch:self.url root:self.root auth:self.auth offset:offset bytes:limit-offset];
        [self.gate lock];
        long long next=self.activeBlock;
        NSData *remainder=self.live;
        self.transfer=nil;
        if (!op.cancelled) self.cursor=next;
        else if (self.demand>=0) self.cursor=self.demand;
        if (retryBlock!=next || op.count>0) failures=0;
        retryBlock=next;
        if (op.ok || op.cancelled) failures=0;
        else if (++failures>=3 || op.code==401 || op.code==403 || op.code==200) {
            self.failedBlock=next;
            if (!self.stale) self.problem=op.code==200?@"服务器忽略了 Range 请求。":@"视频读取中断，请检查连接后重试。";
        }
        [self.gate broadcast]; [self.gate unlock];
        if (persist && remainder.length && !self.stale && (op.cancelled || self.stopped || !op.ok))
            [[BlockStore shared] write:remainder path:[self partial:next]];
        if (failures && failures<3) [NSThread sleepForTimeInterval:.15*failures];
    }
    [self.gate lock]; [self.gate broadcast]; [self.gate unlock];
}
// Indexing runs after the first demux, never changes the playback cursor and
// normally reuses the header and tail blocks already fetched by the player.
- (NSData *)indexBlock:(long long)b {
    if (self.stopped || self.stale || b<0 || b*KPB>=self.total) return nil;
    NSData *hit=[self cached:b];
    if (hit || self.offline) return hit;
    [self.gate lock];
    // Do not start a competing GET for the prefix that the foreground
    // transfer is already delivering. This also covers the next block.
    while (!self.stopped && !self.stale && self.transfer && !self.transfer.cancelled &&
           b>=self.activeBlock && b*KPB<self.activeEnd) {
        [self.gate wait];
    }
    [self.gate unlock];
    hit=[self cached:b];
    if (hit || self.stopped || self.stale) return hit;
    long long need=[self length:b];
    Fetch *op=[self get:self.url at:b*KPB length:need];
    if (!op.ok || op.body.length!=need || ![self check:op]) return nil;
    [self commit:op.body block:b];
    return op.body;
}
#ifndef KP_CACHE_TEST
- (void)index {
    if (!self.persistent || self.saved==self.total) return;
    NSString *ext=self.url.pathExtension.lowercaseString;
    BOOL mkv=[@[@"mkv",@"webm"] containsObject:ext];
    if (!mkv && ![@[@"mp4",@"mov",@"m4v"] containsObject:ext]) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        KPInput input={(__bridge void *)self,self.total,0,32*1024*1024,kpSourceRead};
        KPIndex result=kpBuildIndex(&input,mkv);
        @synchronized(self) { self->_timeline=result; self.indexReady=YES; }
    });
}
- (void)snapshot {
    if (self.updating || !self.persistent || self.stopped || self.saved==self.total) return;
    self.updating=YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        BlockStore *store=[BlockStore shared];
        NSUInteger revision=store.changes;
        BOOL indexed=self.indexReady;
        if (self.measured && self.lastChanges==revision && !indexed) { self.updating=NO; return; }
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
        free(missing); self.saved=saved; self.bars=bars;
        if (indexed) self.indexReady=NO;
        self.lastChanges=revision; self.measured=YES; self.updating=NO;
    });
}
#endif
@end

#ifndef KP_CACHE_TEST
static int kpSourceRead(void *ctx,int64_t pos,uint8_t *out,int count) {
    @autoreleasepool {
        Source *source=(__bridge Source *)ctx;
        long long block=pos/KPB, offset=pos%KPB;
        NSData *d=[source indexBlock:block];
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
        if (!size) return 0;
        long long n=[s readAt:r.position into:out count:size cancelled:^BOOL{ return r.cancelled; }];
        if (n>0) r.position+=n;
        return n;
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

#endif
