#import <stdio.h>
#import <math.h>
#import <UIKit/UIKit.h>
#import <AVKit/AVKit.h>
#import <AVFoundation/AVFoundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <Security/Security.h>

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
@property(nonatomic,copy) void (^completion)(NSArray *,NSString *);
@property(nonatomic,copy) NSString *failure;
@end

@implementation Directory
- (void)load:(NSURL *)url auth:(NSString *)auth done:(void (^)(NSArray *,NSString *))done {
    self.base=url; self.completion=done;
    self.items=[NSMutableSet set]; self.xml=[NSMutableData data];
    NSMutableURLRequest *req=requestFor(url,auth);
    req.HTTPMethod=@"PROPFIND";
    [req setValue:@"1" forHTTPHeaderField:@"Depth"];
    [req setValue:@"application/xml; charset=utf-8" forHTTPHeaderField:@"Content-Type"];
    req.HTTPBody=[@"<d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/></d:prop></d:propfind>" dataUsingEncoding:NSUTF8StringEncoding];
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
    if ([tag isEqual:@"response"]) { self.href=nil; self.folder=NO; self.reading=YES; }
    if ([tag isEqual:@"collection"]) self.folder=YES;
}
- (void)parser:(NSXMLParser *)parser foundCharacters:(NSString *)string { [self.value appendString:string]; }
- (void)parser:(NSXMLParser *)parser didEndElement:(NSString *)tag namespaceURI:(NSString *)ns qualifiedName:(NSString *)q {
    if (!self.reading) return;
    if ([tag isEqual:@"href"] && !self.href) self.href=[self.value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (![tag isEqual:@"response"]) return;
    self.reading=NO;
    if (!self.href.length) return;
    NSURL *u=[NSURL URLWithString:self.href relativeToURL:self.base].absoluteURL;
    if (!inside(u,self.base) || ![u.URLByDeletingLastPathComponent.path isEqual:self.base.path] ||
        [u.path isEqual:self.base.path]) return;
    if (self.folder && !u.hasDirectoryPath) u=[u URLByAppendingPathComponent:@"" isDirectory:YES];
    [self.items addObject:u];
}
@end

@interface ReadPart : NSObject
@property(nonatomic,strong) AVAssetResourceLoadingRequest *load;
@property(nonatomic,strong) NSURLSessionDataTask *task;
@property(nonatomic) long long start, remaining;
@end
@implementation ReadPart
@end

@interface MediaStream : NSObject <AVAssetResourceLoaderDelegate,NSURLSessionDataDelegate>
@property(nonatomic,strong) NSURL *url,*root;
@property(nonatomic,copy) NSString *auth;
@property(nonatomic,strong) NSURLSession *session;
@property(nonatomic,strong) NSMutableDictionary<NSNumber *,ReadPart *> *active;
@end
@implementation MediaStream
- (AVPlayerItem *)item {
    self.active=[NSMutableDictionary dictionary];
    self.session=[NSURLSession sessionWithConfiguration:config() delegate:self delegateQueue:NSOperationQueue.mainQueue];
    NSString *name=[@"kplayer://stream/video." stringByAppendingString:self.url.pathExtension.lowercaseString];
    AVURLAsset *a=[AVURLAsset URLAssetWithURL:[NSURL URLWithString:name] options:nil];
    [a.resourceLoader setDelegate:self queue:dispatch_get_main_queue()];
    return [AVPlayerItem playerItemWithAsset:a];
}
- (void)stop { [self.session invalidateAndCancel]; self.session=nil; [self.active removeAllObjects]; }
- (BOOL)resourceLoader:(AVAssetResourceLoader *)loader shouldWaitForLoadingOfRequestedResource:(AVAssetResourceLoadingRequest *)load {
    if (!self.session || !inside(self.url,self.root)) return NO;
    AVAssetResourceLoadingDataRequest *d=load.dataRequest;
    long long start=MAX(d.requestedOffset,d.currentOffset);
    NSString *r=[NSString stringWithFormat:@"bytes=%lld-",start];
    if (load.contentInformationRequest) r=[r stringByAppendingFormat:@"%lld",start+1];
    else if (!d.requestsAllDataToEndOfResource) r=[r stringByAppendingFormat:@"%lld",MAX(start,d.requestedOffset+d.requestedLength-1)];
    NSMutableURLRequest *req=requestFor(self.url,self.auth);
    [req setValue:r forHTTPHeaderField:@"Range"];
    ReadPart *p=[ReadPart new]; p.load=load; p.start=start;
    p.task=[self.session dataTaskWithRequest:req];
    self.active[@(p.task.taskIdentifier)]=p;
    [p.task resume]; return YES;
}
- (void)resourceLoader:(AVAssetResourceLoader *)loader didCancelLoadingRequest:(AVAssetResourceLoadingRequest *)load {
    for (ReadPart *p in self.active.allValues) if (p.load==load) {
        [self.active removeObjectForKey:@(p.task.taskIdentifier)]; [p.task cancel];
    }
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t willPerformHTTPRedirection:(NSHTTPURLResponse *)reply newRequest:(NSURLRequest *)req completionHandler:(void (^)(NSURLRequest *))done {
    BOOL same=inside(req.URL,self.root);
    if ((!same && ![req.URL.scheme.lowercaseString isEqual:@"https"]) || req.URL.user || req.URL.password) { done(nil); return; }
    NSMutableURLRequest *r=requestFor(req.URL,same && inside(t.currentRequest.URL,self.root) ? [t.currentRequest valueForHTTPHeaderField:@"Authorization"] : nil);
    [r setValue:[t.originalRequest valueForHTTPHeaderField:@"Range"] forHTTPHeaderField:@"Range"];
    done(r);
}
- (void)finish:(NSURLSessionTask *)t error:(NSError *)error {
    ReadPart *p=self.active[@(t.taskIdentifier)];
    if (!p) return;
    [self.active removeObjectForKey:@(t.taskIdentifier)]; [t cancel];
    if (!p.load.isCancelled) {
        if (error) [p.load finishLoadingWithError:error]; else [p.load finishLoading];
    }
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveResponse:(NSURLResponse *)resp completionHandler:(void (^)(NSURLSessionResponseDisposition))done {
    ReadPart *p=self.active[@(t.taskIdentifier)];
    NSHTTPURLResponse *http=(NSHTTPURLResponse *)resp;
    NSString *header=[http valueForHTTPHeaderField:@"Content-Range"];
    long long a=0,b=0,n=0;
    if (!p || http.statusCode!=206 || !header || sscanf(header.UTF8String,"bytes %lld-%lld/%lld",&a,&b,&n)!=3 || a!=p.start || b<a || b>=n) {
        done(NSURLSessionResponseCancel);
        [self finish:t error:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorBadServerResponse userInfo:nil]]; return;
    }
    AVAssetResourceLoadingContentInformationRequest *i=p.load.contentInformationRequest;
    if (i) {
        i.contentType=[UTType typeWithFilenameExtension:self.url.pathExtension].identifier;
        i.contentLength=n; i.byteRangeAccessSupported=YES;
        done(NSURLSessionResponseCancel); [self finish:t error:nil]; return;
    }
    AVAssetResourceLoadingDataRequest *d=p.load.dataRequest;
    p.remaining=(d.requestsAllDataToEndOfResource ? n:MIN(n,d.requestedOffset+d.requestedLength))-p.start;
    done(NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession *)s dataTask:(NSURLSessionDataTask *)t didReceiveData:(NSData *)data {
    ReadPart *p=self.active[@(t.taskIdentifier)];
    if (p.remaining<=0) return;
    NSUInteger length=MIN(data.length,(NSUInteger)p.remaining);
    [p.load.dataRequest respondWithData:length==data.length ? data:[data subdataWithRange:NSMakeRange(0,length)]];
    p.remaining-=length;
    if (!p.remaining) [self finish:t error:nil];
}
- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)error {
    if (!error && self.active[@(t.taskIdentifier)].remaining) error=[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorNetworkConnectionLost userInfo:nil];
    [self finish:t error:error];
}
@end
