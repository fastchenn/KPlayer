#import "Cache.h"
#import "Geometry.h"
#import <QuartzCore/CAMetalLayer.h>

static BOOL kpMedia(NSURL *url) {
    return !url.hasDirectoryPath && [@[@"mkv",@"webm",@"mp4",@"m4v",@"mov",@"ts",@"m2ts",@"avi",@"flv",@"wmv",@"mpg",@"mpeg",@"mp3",@"m4a",@"wav",@"aac",@"ogg",@"opus",@"flac",@"caf",@"aif",@"aiff"] containsObject:url.pathExtension.lowercaseString];
}
static BOOL kpSubtitle(NSURL *video, NSURL *sub) {
    if (sub.hasDirectoryPath || ![@[@"srt",@"vtt",@"ssa",@"ass"] containsObject:sub.pathExtension.lowercaseString]) return NO;
    NSString *base=video.lastPathComponent.stringByDeletingPathExtension.lowercaseString;
    NSString *name=sub.lastPathComponent.stringByDeletingPathExtension.lowercaseString;
    return [name isEqual:base] || [name hasPrefix:[base stringByAppendingString:@"."]];
}
static NSString *kpTime(double seconds) {
    long t=(long)MAX(0,seconds);
    return [NSString stringWithFormat:@"%02ld:%02ld:%02ld",t/3600,t/60%60,t%60];
}

@interface VideoSurface : CAMetalLayer
@end
@implementation VideoSurface
- (void)setDrawableSize:(CGSize)s { if (s.width>1 && s.height>1) [super setDrawableSize:s]; }
@end

@interface WhiteBar : UIControl
@property(nonatomic) double duration,now;
@property(nonatomic,strong) Source *source;
@end
@implementation WhiteBar
- (void)drawRect:(CGRect)rect {
    CGFloat w=self.bounds.size.width-4,y=self.bounds.size.height/2;
    [kpOutline() setFill]; [[UIBezierPath bezierPathWithRoundedRect:box(2,y-3,w,6) cornerRadius:3] fill];
    if (self.duration>0) {
        [[UIColor.whiteColor colorWithAlphaComponent:.65] setFill];
        if (self.source.total && self.source.total==self.source.saved) UIRectFill(box(2,y-3,w,6));
        else for (NSArray *r in self.source.bars) {
            double start=[r[0] doubleValue]/self.duration,end=MIN(1,[r[1] doubleValue]/self.duration);
            if (end>start) UIRectFill(box(2+start*w,y-3,(end-start)*w,6));
        }
    }
    [[mint() colorWithAlphaComponent:self.enabled?1:.38] setFill];
    CGFloat x=self.duration>0?w*MIN(1,MAX(0,self.now/self.duration)):0;
    UIRectFill(box(2,y-1,x,2));
    [[UIBezierPath bezierPathWithRoundedRect:box(.5+x,y-10,3,20) cornerRadius:1.5] fill];
}
- (void)move:(UITouch *)touch {
    self.now=self.duration*MIN(1,MAX(0,([touch locationInView:self].x-2)/MAX(1,self.bounds.size.width-4)));
    [self setNeedsDisplay];
}
- (BOOL)beginTracking:(UITouch *)touch withEvent:(UIEvent *)event { [self move:touch]; return YES; }
- (BOOL)continueTracking:(UITouch *)touch withEvent:(UIEvent *)event { [self move:touch]; return YES; }
- (void)endTracking:(UITouch *)touch withEvent:(UIEvent *)event {
    if (touch) { [self move:touch]; [self sendActionsForControlEvents:UIControlEventValueChanged]; }
}
@end

#import "Episodes.h"
@interface Watch : UIViewController <UIDocumentPickerDelegate,UIGestureRecognizerDelegate> {
    mpv_handle *_mpv;
}
@property(nonatomic,strong) NSURL *url;
@property(nonatomic,strong) Source *stream;
@property(nonatomic,strong) VideoSurface *surface;
@property(nonatomic,strong) CALayer *viewport;
@property(nonatomic) double videoWidth,videoHeight;
@property(nonatomic,strong) NSTimer *timer;
@property(nonatomic,copy) NSString *libraryID,*temp;
@property(nonatomic,strong) WhiteBar *bar;
@property(nonatomic,strong) UILabel *clock,*status,*toast;
@property(nonatomic,strong) UIView *controls;
@property(nonatomic,strong) UIButton *toggle,*speed,*tracks,*episodes;
@property(nonatomic) BOOL scoped,closed,loaded,paused,swiping,ended;
@property(nonatomic) double position,duration,swipeStart,rate,lastTouch,toastUntil;
@property(nonatomic) int ticks;
@property(nonatomic,strong) NSDictionary *sizes,*versions;
@property(nonatomic,strong) NSArray *demoFiles;
@property(nonatomic,copy) NSString *serverName;
@property(nonatomic,strong) UIView *header,*meta,*preview,*topInfo,*divider;
@property(nonatomic,strong) UIButton *rewindButton,*advanceButton,*expandButton,*lockButton,*audio,*retry;
@property(nonatomic,strong) UILabel *endTime,*fileInfo,*gestureLabel;
@property(nonatomic,strong) CAGradientLayer *topShade,*bottomShade;
@property(nonatomic) BOOL demo,explicitResume,fullscreen,locked,boosting;
@property(nonatomic) UIInterfaceOrientation originalOrientation;
@property(nonatomic) double sampleTime;
@property(nonatomic) long long bytesPerSecond,lastBytes,diskSpeed,lastDisk;
@end
@implementation Watch
#import "PlayerLayout.inc"
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (self.timer || self.closed || self.demo) return;
    self.sampleTime=CACurrentMediaTime();
    self.lastTouch=CACurrentMediaTime(); UIApplication.sharedApplication.idleTimerDisabled=YES;
    self.timer=[NSTimer scheduledTimerWithTimeInterval:0.18 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryPlayback error:NULL];
    [AVAudioSession.sharedInstance setActive:YES error:NULL];
    if (!self.stream) self.scoped=[self.url startAccessingSecurityScopedResource];
    Source *source=self.stream;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
        BOOL good=!source || [source prepare];
        dispatch_async(dispatch_get_main_queue(),^{
            if (self.closed) return;
            if (good) [self start];
            else [self failure:source.problem];
        });
    });
}
- (void)failure:(NSString *)reason {
    self.toast.text=reason?:@"无法打开媒体，请检查格式或网络。"; self.toast.hidden=NO;
    self.toastUntil=DBL_MAX; self.retry.hidden=NO; self.locked=NO; [self visible:YES]; [self.view setNeedsLayout];
}
- (void)start {
    _mpv=mpv_create();
    if (!_mpv) { [self failure:@"无法启动 libmpv。"]; return; }
    int64_t wid=(int64_t)(__bridge void *)self.surface;
    mpv_set_option(_mpv,"wid",MPV_FORMAT_INT64,&wid);
    NSDictionary *opts=@{@"vo":@"gpu-next",@"gpu-api":@"vulkan",@"gpu-context":@"moltenvk",
                         @"hwdec":[defaults() boolForKey:@"softwareOnly"]?@"no":@"videotoolbox",@"config":@"no",@"load-scripts":@"no",
                         @"sub-auto":@"no",@"audio-file-auto":@"no",@"autoload-files":@"no",
                         @"ytdl":@"no",@"osc":@"no",@"input-default-bindings":@"no",
                         @"sub-use-margins":@"no",@"keep-open":@"yes",@"idle":@"yes",@"cache":@"yes",@"demuxer-max-bytes":@"32MiB",
                         @"demuxer-max-back-bytes":@"12MiB",@"demuxer-readahead-secs":@"10",
                         @"slang":@"zh,chi,zho,chs,cht",@"sub-font":@"PingFang SC",@"sub-font-size":@"43",
                         @"speed":[NSString stringWithFormat:@"%g",self.rate]};
    for (NSString *k in opts) mpv_set_option_string(_mpv,k.UTF8String,[opts[k] UTF8String]);
    NSDictionary *last=watched(self.libraryID,self.url);
    if (last && ![last[@"completed"] boolValue] && (self.explicitResume || ![defaults() boolForKey:@"noResume"]))
        mpv_set_option_string(_mpv,"start",[last[@"seconds"] stringValue].UTF8String);
    if (mpv_initialize(_mpv)<0) { [self failure:@"libmpv 初始化失败。"]; return; }
    if (self.stream && mpv_stream_cb_add_ro(_mpv,"kplayer",(__bridge void *)self.stream,kpOpenMedia)<0) {
        [self failure:@"无法启用媒体读取通道。"]; return;
    }
    mpv_observe_property(_mpv,1,"time-pos",MPV_FORMAT_DOUBLE);
    mpv_observe_property(_mpv,2,"duration",MPV_FORMAT_DOUBLE);
    mpv_observe_property(_mpv,3,"pause",MPV_FORMAT_FLAG);
    mpv_observe_property(_mpv,4,"eof-reached",MPV_FORMAT_FLAG);
    mpv_observe_property(_mpv,5,"track-list/count",MPV_FORMAT_INT64);
    mpv_observe_property(_mpv,6,"paused-for-cache",MPV_FORMAT_FLAG);
    mpv_observe_property(_mpv,7,"dwidth",MPV_FORMAT_INT64);
    mpv_observe_property(_mpv,8,"dheight",MPV_FORMAT_INT64);
    NSString *path=self.stream?self.stream.token:self.url.path;
    const char *cmd[]={"loadfile",path.UTF8String,"replace",NULL};
    if (mpv_command_async(_mpv,0,cmd)<0) [self failure:@"无法载入文件。"];
    [self.stream warm];
}
- (void)set:(const char *)key value:(NSString *)value {
    if (!_mpv) return;
    const char *cmd[]={"set",key,value.UTF8String,NULL}; mpv_command_async(_mpv,0,cmd);
}
- (void)tick {
    double now=CACurrentMediaTime();
    if (now>self.toastUntil && self.loaded) self.toast.hidden=YES;
    if (!_mpv) return;
    for (int i=0;i<128;i++) {
        mpv_event *ev=mpv_wait_event(_mpv,0);
        if (ev->event_id==MPV_EVENT_NONE) break;
        if (ev->event_id==MPV_EVENT_FILE_LOADED) {
            self.loaded=YES; self.toast.hidden=YES; self.lastTouch=now;
            [self updateState]; [self menus]; [self.stream index]; [self subtitles];
        }
        if (ev->event_id==MPV_EVENT_END_FILE && ((mpv_event_end_file *)ev->data)->reason==MPV_END_FILE_REASON_ERROR)
            [self failure:self.stream.problem?:@"播放失败，请检查媒体编码、网络和缓存是否完整。"];
        if (ev->event_id!=MPV_EVENT_PROPERTY_CHANGE) continue;
        mpv_event_property *p=ev->data;
        if (!p || !p->data || p->format==MPV_FORMAT_NONE) continue;
        if ((ev->reply_userdata==7 || ev->reply_userdata==8) && p->format==MPV_FORMAT_INT64) {
            if (ev->reply_userdata==7) self.videoWidth=*(int64_t *)p->data;
            else self.videoHeight=*(int64_t *)p->data;
            [self.view setNeedsLayout];
        }
        if (ev->reply_userdata==1 && isfinite(*(double *)p->data)) self.position=*(double *)p->data;
        if (ev->reply_userdata==2 && isfinite(*(double *)p->data)) { self.duration=*(double *)p->data; [self updateState]; }
        if (ev->reply_userdata==3) {
            self.paused=*(int *)p->data;
            [self updateState];
            if (self.paused && !self.locked) { [self visible:YES]; [self record]; }
        }
        if (ev->reply_userdata==4) { self.ended=*(int *)p->data; [self updateState]; if (self.ended) [self record]; }
        if (ev->reply_userdata==5 && self.loaded) [self menus];
        if (ev->reply_userdata==6 && self.loaded && self.retry.hidden) {
            if (*(int *)p->data) { [self show:@"正在缓冲…"]; self.toastUntil=DBL_MAX; }
            else if ([self.toast.text isEqual:@"正在缓冲…"]) self.toast.hidden=YES;
        }
    }
    if (!self.loaded) {
        if (self.stream && self.retry.hidden) [self updateStatus];
        return;
    }
    if (self.fullscreen && !self.presentedViewController && (self.locked||!self.paused) && !self.swiping && !self.bar.tracking && now-self.lastTouch>4 && !self.controls.hidden) [self visible:NO];
    if (self.ticks++%8==0) [self.stream snapshot];
    if (self.ticks%28==0) [self record];
    if (!self.swiping && !self.bar.tracking) self.bar.now=self.position;
    self.bar.duration=self.duration;
    [self.bar setNeedsDisplay];
    [self updateStatus];
}
- (void)visible:(BOOL)yes {
    self.controls.hidden=self.fullscreen && !yes;
    self.header.hidden=self.locked||self.controls.hidden;
    self.lastTouch=CACurrentMediaTime();
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gesture shouldReceiveTouch:(UITouch *)touch {
    if (!self.fullscreen || [touch.view isDescendantOfView:self.controls] ||
        [touch.view isDescendantOfView:self.header] || [touch.view isKindOfClass:UIControl.class]) return NO;
    if ([gesture isKindOfClass:UITapGestureRecognizer.class]) return YES;
    return !self.locked && self.loaded && self.retry.hidden;
}
- (BOOL)gestureRecognizerShouldBegin:(UIGestureRecognizer *)gesture {
    if ([gesture isKindOfClass:UIPanGestureRecognizer.class]) {
        CGPoint velocity=[(UIPanGestureRecognizer *)gesture velocityInView:self.view];
        return fabs(velocity.x)>fabs(velocity.y) && self.duration>0;
    }
    if ([gesture isKindOfClass:UILongPressGestureRecognizer.class]) return !self.paused;
    return YES;
}
- (void)tap { [self visible:self.controls.hidden]; }
- (void)playPause {
    if (self.ended) [self seek:0];
    [self set:"pause" value:self.paused||self.ended?@"no":@"yes"]; self.lastTouch=CACurrentMediaTime();
}
- (void)seek:(double)t {
    if (!self.loaded || !_mpv || self.duration<=0) return;
    NSString *target=[NSString stringWithFormat:@"%.3f",MAX(0,MIN(t,self.duration-0.05))];
    const char *cmd[]={"seek",target.UTF8String,"absolute+exact",NULL}; mpv_command_async(_mpv,0,cmd);
    self.lastTouch=CACurrentMediaTime();
}
- (void)slide { [self seek:self.bar.now]; }
- (void)nextTen { [self seek:self.position+10]; }
- (void)backTen { [self seek:self.position-10]; }
- (void)swipe:(UIPanGestureRecognizer *)pan {
    if (pan.state==UIGestureRecognizerStateBegan) {
        self.swipeStart=self.position; self.swiping=YES; [self visible:NO]; self.gestureLabel.hidden=NO;
    }
    double delta=[pan translationInView:self.view].x/self.view.bounds.size.width*MIN(120,self.duration);
    self.bar.now=MIN(self.duration,MAX(0,self.swipeStart+delta));
    self.gestureLabel.text=[NSString stringWithFormat:@"%@/%@",kpTime(self.bar.now),kpTime(self.duration)];
    if (pan.state>=UIGestureRecognizerStateEnded) {
        if (pan.state==UIGestureRecognizerStateEnded) [self slide];
        self.swiping=NO; self.gestureLabel.hidden=YES;
    }
}
- (void)hold:(UILongPressGestureRecognizer *)g {
    if (g.state==UIGestureRecognizerStateBegan) {
        self.boosting=YES; [self set:"speed" value:@"2"]; [self visible:NO];
        self.gestureLabel.text=@"2X"; self.gestureLabel.hidden=NO;
    }
    if (g.state>=UIGestureRecognizerStateEnded) [self resetGesture];
}
- (void)resetGesture {
    if (self.boosting) [self set:"speed" value:[@(self.rate) stringValue]];
    self.boosting=NO; self.swiping=NO; self.gestureLabel.hidden=YES;
}
- (void)subtitles {
    Source *source=self.stream;
    if (!source) return;
    NSArray *files=source.siblings;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        NSArray *matches=files;
        if (!matches && source.persistent) {
            NSMutableArray *saved=[NSMutableArray array];
            for (NSString *n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:source.folder error:NULL])
                if (kpSubtitle(source.url,[NSURL fileURLWithPath:n])) [saved addObject:[NSURL fileURLWithPath:[source.folder stringByAppendingPathComponent:n]]];
            matches=saved;
        }
        int count=0;
        for (NSURL *url in matches) @autoreleasepool {
            if (!kpSubtitle(source.url,url) || source.stopped || count>=8) continue;
            NSString *path=url.path;
            if (!url.isFileURL) {
                NSString *dir=source.persistent?source.folder:self.temp;
                path=[dir stringByAppendingPathComponent:url.lastPathComponent];
                if (!source.offline) {
                    Fetch *f=[source get:url at:-1 length:4*1024*1024];
                    if (f.ok && !source.stopped) {
                        [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
                        [f.body writeToFile:path atomically:YES];
                    }
                }
            }
            if (![NSFileManager.defaultManager fileExistsAtPath:path]) continue;
            BOOL first=(count++==0);
            dispatch_async(dispatch_get_main_queue(),^{ [self addSubtitle:path select:first]; });
        }
    });
}
- (void)addSubtitle:(NSString *)path select:(BOOL)select {
    if (!_mpv || self.closed) return;
    const char *args[]={"sub-add",path.fileSystemRepresentation,select?"select":"auto",path.lastPathComponent.UTF8String,NULL};
    mpv_command_async(_mpv,0,args);
}
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    NSURL *url=urls.firstObject;
    if (!url || ![@[@"ass",@"ssa",@"vtt",@"srt"] containsObject:url.pathExtension.lowercaseString]) { [self show:@"请选择 SRT、ASS、SSA 或 VTT"]; return; }
    [self addSubtitle:url.path select:YES];
}
- (NSString *)property:(NSString *)name {
    char *raw=mpv_get_property_string(_mpv,name.UTF8String);
    if (!raw) return @"";
    NSString *v=[NSString stringWithUTF8String:raw]; mpv_free(raw); return v?:@"";
}
- (void)menus {
    __weak Watch *weak=self;
    NSMutableArray *rates=[NSMutableArray array];
    for (NSNumber *r in @[@0.5,@0.75,@1,@1.25,@1.5,@1.75,@2,@2.5,@3]) {
        UIAction *a=[UIAction actionWithTitle:[NSString stringWithFormat:@"%@×",r] image:nil identifier:nil handler:^(UIAction *action) {
            weak.rate=r.doubleValue; [defaults() setDouble:weak.rate forKey:@"speed"];
            [weak set:"speed" value:r.stringValue]; [weak menus];
        }];
        a.state=self.rate==r.doubleValue?UIMenuElementStateOn:UIMenuElementStateOff; [rates addObject:a];
    }
    self.speed.menu=[UIMenu menuWithChildren:rates];
    [self.view setNeedsLayout];
    NSMutableArray *sounds=[NSMutableArray array];
    [sounds addObject:[UIAction actionWithTitle:@"关闭音轨" image:nil identifier:nil handler:^(UIAction *action){ [weak set:"aid" value:@"no"]; }]];
    NSMutableArray *tracks=[NSMutableArray array];
    [tracks addObject:[UIAction actionWithTitle:@"关闭字幕" image:nil identifier:nil handler:^(UIAction *action){ [weak set:"sid" value:@"no"]; }]];
    [tracks addObject:[UIAction actionWithTitle:@"导入字幕…" image:nil identifier:nil handler:^(UIAction *action) {
        UIDocumentPickerViewController *picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:YES];
        picker.delegate=weak; [weak presentViewController:picker animated:YES completion:nil];
    }]];
    if (self.loaded && _mpv) {
        int n=MIN(150,[self property:@"track-list/count"].intValue);
        for (int i=0;i<n;i++) {
            NSString *base=[NSString stringWithFormat:@"track-list/%d/",i];
            NSString *type=[self property:[base stringByAppendingString:@"type"]];
            BOOL audio=[type isEqual:@"audio"];
            if (!audio && ![type isEqual:@"sub"]) continue;
            NSString *trackID=[self property:[base stringByAppendingString:@"id"]];
            NSString *title=[NSString stringWithFormat:@"%@ %@ · %@ %@",audio?@"音轨":@"字幕",trackID,
                             [self property:[base stringByAppendingString:@"lang"]],[self property:[base stringByAppendingString:@"title"]]];
            [(audio?sounds:tracks) addObject:[UIAction actionWithTitle:title image:nil identifier:nil handler:^(UIAction *action) {
                [weak set:audio?"aid":"sid" value:trackID];
            }]];
        }
    }
    self.audio.menu=[UIMenu menuWithTitle:@"音轨" children:sounds];
    self.tracks.menu=[UIMenu menuWithTitle:@"字幕" children:tracks];
}
- (void)showEpisodes {
    if (!self.stream && !self.demo) return;
    __weak Watch *weak=self;
    Episodes *vc=[Episodes new]; vc.current=self.url;
    vc.modalPresentationStyle=UIModalPresentationOverFullScreen;
    vc.modalTransitionStyle=UIModalTransitionStyleCrossDissolve;
    vc.choose=^(NSURL *url){ if (![weak.url isEqual:url]) [weak restart:url]; };
    __weak Episodes *dialog=vc;
    vc.refresh=^{
        Source *s=weak.stream;
        Directory *request=[Directory new]; __weak Directory *ref=request;
        [request load:weak.url.URLByDeletingLastPathComponent auth:s.auth done:^(NSArray *files,NSString *err) {
            if (err) { dialog.failed=YES; [dialog.view setNeedsLayout]; return; }
            s.siblings=files; weak.sizes=ref.sizes; weak.versions=ref.versions; [dialog populate:files];
        }];
    };
    [self presentViewController:vc animated:YES completion:nil];
    if (self.demo) [vc populate:self.demoFiles];
    else if (self.stream.siblings) [vc populate:self.stream.siblings];
    else vc.refresh();
}
- (void)record {
    if (!self.libraryID || !self.loaded || self.duration<=0 || (self.position<=0 && !self.ended)) return;
    saveRecord(self.libraryID,self.url,self.position,self.duration,self.ended);
}
- (void)background:(NSNotification *)n { [self resetGesture]; [self set:"pause" value:@"yes"]; [self set:"vid" value:@"no"]; [self record]; }
- (void)foreground:(NSNotification *)n { [self set:"vid" value:@"auto"]; }
- (void)interruption:(NSNotification *)n {
    if ([n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue]==AVAudioSessionInterruptionTypeBegan) [self set:"pause" value:@"yes"];
}
- (void)restart:(NSURL *)url {
    if (!url || self.closed) return;
    Watch *next=[Watch new]; next.url=url; next.libraryID=self.libraryID;
    next.fullscreen=self.fullscreen; next.originalOrientation=self.originalOrientation;
    next.sizes=self.sizes; next.versions=self.versions; next.serverName=self.serverName; next.demo=self.demo; next.demoFiles=self.demoFiles;
    if (self.stream) {
        Source *s=[Source new]; s.url=url; s.root=self.stream.root; s.auth=self.stream.auth;
        s.libraryID=self.libraryID; s.siblings=self.stream.siblings; s.listedSize=[self.sizes[url] longLongValue]; s.versionHint=self.versions[url]; next.stream=s;
    }
    [self stop]; [self.navigationController setViewControllers:@[next] animated:NO];
}
- (void)stop {
    if (self.closed) return;
    self.closed=YES; [self.timer invalidate]; self.timer=nil; [self record];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    UIApplication.sharedApplication.idleTimerDisabled=NO;
    [self.stream stop];
    mpv_handle *handle=_mpv; _mpv=NULL;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
        if (handle) mpv_terminate_destroy(handle);
        if (self.scoped) [self.url stopAccessingSecurityScopedResource];
        [NSFileManager.defaultManager removeItemAtPath:self.temp error:NULL];
        dispatch_async(dispatch_get_main_queue(),^{ [self.surface removeFromSuperlayer]; });
    });
}
- (void)close {
    [self stop]; [self dismissViewControllerAnimated:YES completion:nil];
}
@end
