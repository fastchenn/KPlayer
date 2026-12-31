#import "Stream.h"
#import <stdio.h>
#import <math.h>
#import <Foundation/Foundation.h>
#ifndef KP_CACHE_TEST
#import <UIKit/UIKit.h>
#import <AVKit/AVKit.h>
#import <AVFoundation/AVFoundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <Security/Security.h>
#endif

static BOOL valid(NSURL *u) {
    if (!u.host.length || u.user || u.password || u.query || u.fragment ||
        ![@[@"http",@"https"] containsObject:u.scheme.lowercaseString]) return NO;
    NSString *path = [NSURLComponents componentsWithURL:u resolvingAgainstBaseURL:YES].percentEncodedPath;
    for (NSString *p in [path componentsSeparatedByString:@"/"]) {
        NSString *d = p.stringByRemovingPercentEncoding;
        if (!d || [d isEqual:@"."] || [d isEqual:@".."] || [d containsString:@"/"] ||
            [d containsString:@"\\"] || [d rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound) return NO;
    }
    return YES;
}

static BOOL inside(NSURL *u, NSURL *root) {
    if (!valid(u) || ![u.scheme.lowercaseString isEqual:root.scheme.lowercaseString] ||
        ![u.host.lowercaseString isEqual:root.host.lowercaseString] || u.port.integerValue != root.port.integerValue) return NO;
    NSString *path = root.path;
    return [path isEqual:@"/"] || [u.path isEqual:path] || [u.path hasPrefix:[path stringByAppendingString:@"/"]];
}

static NSURLSessionConfiguration *config(void) {
    NSURLSessionConfiguration *c = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    c.URLCache = nil;
    c.URLCredentialStorage = nil;
    c.HTTPCookieStorage = nil;
    c.timeoutIntervalForRequest = 30;
    return c;
}

static NSMutableURLRequest *requestFor(NSURL *url, NSString *auth) {
    NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:url];
    [r setValue:auth forHTTPHeaderField:@"Authorization"];
    [r setValue:@"identity" forHTTPHeaderField:@"Accept-Encoding"];
    return r;
}

@interface Directory : NSObject <NSXMLParserDelegate,NSURLSessionDataDelegate>
@property(nonatomic,strong) NSURL *base;
@property(nonatomic,strong) NSMutableData *xml;
@property(nonatomic,strong) NSMutableString *value;
@property(nonatomic,copy) NSString *href;
@property(nonatomic) BOOL multi, folder, reading;
@property(nonatomic,strong) NSMutableSet<NSURL *> *items;
@property(nonatomic,strong) NSMutableDictionary<NSURL *,NSNumber *> *sizes;
@property(nonatomic,strong) NSNumber *entrySize;
@property(nonatomic,strong) NSMutableDictionary<NSURL *,NSString *> *versions;
@property(nonatomic,copy) NSString *etag,*modified;
@property(nonatomic,copy) void (^completion)(NSArray *,NSString *);
@property(nonatomic,copy) NSString *failure;
@end

@implementation Directory
- (void)load:(NSURL *)url auth:(NSString *)auth done:(void (^)(NSArray *,NSString *))done {
    self.base=url; self.completion=done;
    self.versions=[NSMutableDictionary dictionary]; self.sizes=[NSMutableDictionary dictionary]; self.items=[NSMutableSet set]; self.xml=[NSMutableData data];
    NSMutableURLRequest *req=requestFor(url,auth);
    req.HTTPMethod=@"PROPFIND";
    [req setValue:@"1" forHTTPHeaderField:@"Depth"];
    [req setValue:@"application/xml; charset=utf-8" forHTTPHeaderField:@"Content-Type"];
    req.HTTPBody=[@"<d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/><d:getcontentlength/><d:getetag/><d:getlastmodified/></d:prop></d:propfind>" dataUsingEncoding:NSUTF8StringEncoding];
    NSURLSession *s=[NSURLSession sessionWithConfiguration:config() delegate:self delegateQueue:NSOperationQueue.mainQueue];
    [[s dataTaskWithRequest:req] resume];
    [s finishTasksAndInvalidate];
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t willPerformHTTPRedirection:(NSHTTPURLResponse *)r newRequest:(NSURLRequest *)req completionHandler:(void (^)(NSURLRequest *))done { done(nil); }
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)data {
    if (self.xml.length+data.length>4194304) { self.failure=@"目录超过 4 MB，请连接一个子目录。"; [t cancel]; }
    else [self.xml appendData:data];
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)err {
    NSInteger code=((NSHTTPURLResponse *)t.response).statusCode;
    if (self.failure || err) { self.completion(nil,self.failure ?: err.localizedDescription); return; }
    if (code!=207 && code!=200) {
        self.completion(nil,[NSString stringWithFormat:@"HTTP %ld，请检查账号和 WebDAV 最终地址。",(long)code]); return;
    }
    NSXMLParser *p=[[NSXMLParser alloc] initWithData:self.xml];
    p.shouldProcessNamespaces=YES; p.shouldResolveExternalEntities=NO; p.delegate=self;
    NSString *xml=[[NSString alloc] initWithData:self.xml encoding:NSUTF8StringEncoding];
    if (!xml || [xml containsString:@"<!DOCTYPE"] || ![p parse] || !self.multi) {
        self.completion(nil,@"未收到有效的 WebDAV 目录。"); return;
    }
    NSArray *result=[self.items.allObjects sortedArrayUsingComparator:^NSComparisonResult(NSURL *a,NSURL *b) {
        if (a.hasDirectoryPath!=b.hasDirectoryPath) return a.hasDirectoryPath ? NSOrderedAscending:NSOrderedDescending;
        return [a.lastPathComponent localizedStandardCompare:b.lastPathComponent];
    }];
    self.completion(result,nil);
}
- (void)parser:(NSXMLParser *)parser didStartElement:(NSString *)tag namespaceURI:(NSString *)ns qualifiedName:(NSString *)q attributes:(NSDictionary *)attrs {
    self.value=[NSMutableString string];
    if ([tag isEqual:@"multistatus"]) self.multi=YES;
    if ([tag isEqual:@"response"]) { self.href=nil; self.entrySize=nil; self.etag=nil; self.modified=nil; self.folder=NO; self.reading=YES; }
    if ([tag isEqual:@"collection"]) self.folder=YES;
}
- (void)parser:(NSXMLParser *)parser foundCharacters:(NSString *)string { [self.value appendString:string]; }
- (void)parser:(NSXMLParser *)parser didEndElement:(NSString *)tag namespaceURI:(NSString *)ns qualifiedName:(NSString *)q {
    if (!self.reading) return;
    if ([tag isEqual:@"href"] && !self.href) self.href=[self.value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if ([tag isEqual:@"getetag"]) self.etag=[self.value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if ([tag isEqual:@"getlastmodified"]) self.modified=[self.value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if ([tag isEqual:@"getcontentlength"] && self.value.length) {
        NSScanner *scanner=[NSScanner scannerWithString:self.value]; long long value=0;
        if ([scanner scanLongLong:&value] && value>=0) self.entrySize=@(value);
    }
    if (![tag isEqual:@"response"]) return;
    self.reading=NO;
    if (!self.href.length) return;
    NSURL *u=[NSURL URLWithString:self.href relativeToURL:self.base].absoluteURL;
    if (!inside(u,self.base) || ![u.URLByDeletingLastPathComponent.path isEqual:self.base.path] ||
        [u.path isEqual:self.base.path]) return;
    if (self.folder && !u.hasDirectoryPath) u=[u URLByAppendingPathComponent:@"" isDirectory:YES];
    [self.items addObject:u];
    if (!self.folder && (self.etag.length || self.modified.length)) self.versions[u]=self.etag.length?self.etag:self.modified;
    if (!self.folder && self.entrySize) self.sizes[u]=self.entrySize;
}
@end

// Bounded requests only on worker threads. Each fetch validates the response
// before accepting its bytes. Never forward WebDAV secrets to redirect hosts.
@class Fetch;
@interface FetchPool : NSObject <NSURLSessionDataDelegate>
@property(nonatomic,strong) NSURLSession *session;
@property(nonatomic,strong) NSMutableDictionary<NSNumber *,Fetch *> *calls;
- (void)start:(Fetch *)operation request:(NSURLRequest *)request;
@end
@interface Fetch : NSObject <NSURLSessionDataDelegate>
@property(nonatomic,strong) FetchPool *pool;
@property(nonatomic,copy) BOOL (^receive)(Fetch *,NSData *);
@property(nonatomic) NSUInteger count;
@property(atomic) BOOL cancelled;
@property(nonatomic,strong) NSURL *root;
@property(nonatomic,strong) NSMutableData *body;
@property(nonatomic,strong) NSString *tag;
@property(nonatomic) long long offset, total;
@property(nonatomic) NSUInteger limit;
@property(nonatomic) BOOL ranged, valid, ok;
@property(nonatomic,strong) dispatch_semaphore_t signal;
@property(atomic,strong) NSURLSessionDataTask *task;
@property(nonatomic) NSInteger code;
@end
@implementation Fetch
- (void)cancel { self.cancelled=YES; [self.task cancel]; }
- (void)fetch:(NSURL *)url root:(NSURL *)root auth:(NSString *)auth offset:(long long)offset bytes:(NSUInteger)limit {
    if (!inside(url,root) || NSThread.isMainThread) return;
    self.root=root; self.limit=limit; self.ranged=offset>=0; self.offset=offset;
    self.body=[NSMutableData data]; self.signal=dispatch_semaphore_create(0);
    NSMutableURLRequest *r=requestFor(url,auth);
    if (self.ranged) [r setValue:[NSString stringWithFormat:@"bytes=%lld-%lld",offset,offset+(long long)limit-1] forHTTPHeaderField:@"Range"];
    [self.pool start:self request:r];
    dispatch_semaphore_wait(self.signal,DISPATCH_TIME_FOREVER);
    self.receive=nil;
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)http newRequest:(NSURLRequest *)req completionHandler:(void (^)(NSURLRequest *))done {
    BOOL same=inside(req.URL,self.root);
    if ((!same && ![req.URL.scheme.lowercaseString isEqual:@"https"]) || req.URL.user || req.URL.password) { done(nil); return; }
    NSMutableURLRequest *r=requestFor(req.URL,same && inside(task.currentRequest.URL,self.root)?[task.currentRequest valueForHTTPHeaderField:@"Authorization"]:nil);
    [r setValue:[task.originalRequest valueForHTTPHeaderField:@"Range"] forHTTPHeaderField:@"Range"];
    done(r);
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveResponse:(NSURLResponse *)resp completionHandler:(void (^)(NSURLSessionResponseDisposition))done {
    NSHTTPURLResponse *http=(NSHTTPURLResponse *)resp;
    self.code=http.statusCode;
    self.tag=[http valueForHTTPHeaderField:@"ETag"] ?: [http valueForHTTPHeaderField:@"Last-Modified"];
    if (self.ranged) {
        long long a,b,n;
        NSString *h=[http valueForHTTPHeaderField:@"Content-Range"];
        if (self.code==206 && h && sscanf(h.UTF8String,"bytes %lld-%lld/%lld",&a,&b,&n)==3 &&
            kpValidRange(self.offset,self.limit,a,b,n)) {
            self.total=n; self.limit=(NSUInteger)(b-a+1); self.valid=YES;
        }
    } else self.valid=self.code==200 && resp.expectedContentLength<=(long long)self.limit;
    done(self.valid?NSURLSessionResponseAllow:NSURLSessionResponseCancel);
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)data {
    if (self.cancelled || data.length>self.limit-self.count) { self.valid=NO; [t cancel]; return; }
    if (self.receive) {
        if (!self.receive(self,data)) { self.valid=NO; [t cancel]; return; }
    } else [self.body appendData:data];
    self.count+=data.length;
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)error {
    self.ok=self.valid && !error && self.count>0 && (!self.ranged || self.count==self.limit);
    dispatch_semaphore_signal(self.signal);
}
@end

// One ephemeral connection pool per open video. Delegate callbacks are serial.
// No credentials, cookies or redirect targets are shared between libraries.
@implementation FetchPool
- (instancetype)init {
    if ((self=[super init])) {
        _calls=[NSMutableDictionary dictionary];
        NSURLSessionConfiguration *cfg=config();
        cfg.HTTPMaximumConnectionsPerHost=4;
        _session=[NSURLSession sessionWithConfiguration:cfg delegate:self delegateQueue:nil];
    }
    return self;
}
- (void)start:(Fetch *)operation request:(NSURLRequest *)request {
    @synchronized(self) {
        if (!self.session || operation.cancelled) { dispatch_semaphore_signal(operation.signal); return; }
        NSURLSessionDataTask *t=[self.session dataTaskWithRequest:request];
        self.calls[@(t.taskIdentifier)]=operation; operation.task=t;
        [t resume]; if (operation.cancelled) [t cancel];
    }
}
- (void)close {
    @synchronized(self) { [self.session invalidateAndCancel]; self.session=nil; }
}
- (Fetch *)call:(NSURLSessionTask *)task {
    @synchronized(self) { return self.calls[@(task.taskIdentifier)]; }
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t willPerformHTTPRedirection:(NSHTTPURLResponse *)h newRequest:(NSURLRequest *)req completionHandler:(void (^)(NSURLRequest *))done {
    [[self call:t] URLSession:s task:t willPerformHTTPRedirection:h newRequest:req completionHandler:done];
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveResponse:(NSURLResponse *)resp completionHandler:(void (^)(NSURLSessionResponseDisposition))done {
    [[self call:t] URLSession:s dataTask:t didReceiveResponse:resp completionHandler:done];
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)data {
    [[self call:t] URLSession:s dataTask:t didReceiveData:data];
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)error {
    Fetch *f=[self call:t];
    @synchronized(self) { [self.calls removeObjectForKey:@(t.taskIdentifier)]; }
    [f URLSession:s task:t didCompleteWithError:error];
}
@end
