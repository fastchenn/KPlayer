#import "Cache.h"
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
    CGFloat w=self.bounds.size.width-16,y=self.bounds.size.height/2;
    [UIColor.darkGrayColor setFill]; UIRectFill(CGRectMake(8,y-2,w,4));
    if (self.duration<=0) return;
    [UIColor.whiteColor setFill];
    if (self.source.total && self.source.total==self.source.saved) UIRectFill(CGRectMake(8,y-2,w,4));
    else for (NSArray *r in self.source.bars) {
        double start=[r[0] doubleValue]/self.duration,end=MIN(1,[r[1] doubleValue]/self.duration);
        if (end>start) UIRectFill(CGRectMake(8+start*w,y-2,(end-start)*w,4));
    }
    [mint() setFill];
    CGFloat x=w*MIN(1,MAX(0,self.now/self.duration));
    UIRectFill(CGRectMake(8,y+3,x,2));
    [[UIBezierPath bezierPathWithOvalInRect:CGRectMake(1+x,y-7,14,14)] fill];
}
- (void)move:(UITouch *)touch {
    self.now=self.duration*MIN(1,MAX(0,([touch locationInView:self].x-8)/MAX(1,self.bounds.size.width-16)));
    [self setNeedsDisplay];
}
- (BOOL)beginTracking:(UITouch *)touch withEvent:(UIEvent *)event { [self move:touch]; return YES; }
- (BOOL)continueTracking:(UITouch *)touch withEvent:(UIEvent *)event { [self move:touch]; return YES; }
- (void)endTracking:(UITouch *)touch withEvent:(UIEvent *)event {
    if (touch) { [self move:touch]; [self sendActionsForControlEvents:UIControlEventValueChanged]; }
}
@end

@interface Watch : UIViewController <UIDocumentPickerDelegate,UIGestureRecognizerDelegate> {
    mpv_handle *_mpv;
}
@property(nonatomic,strong) NSURL *url;
@property(nonatomic,strong) Source *stream;
@property(nonatomic,strong) VideoSurface *surface;
@property(nonatomic,strong) NSTimer *timer;
@property(nonatomic,copy) NSString *libraryID,*temp;
@property(nonatomic,strong) WhiteBar *bar;
@property(nonatomic,strong) UILabel *clock,*status,*toast;
@property(nonatomic,strong) UIView *controls;
@property(nonatomic,strong) UIButton *toggle,*speed,*tracks,*episodes;
@property(nonatomic) BOOL scoped,closed,loaded,paused,swiping,ended;
@property(nonatomic) double position,duration,swipeStart,rate,lastTouch,toastUntil;
@property(nonatomic) int ticks;
@end
@implementation Watch
- (BOOL)prefersStatusBarHidden { return YES; }
- (UIButton *)button:(NSString *)icon label:(NSString *)title action:(SEL)action {
    UIButton *b=[UIButton buttonWithType:UIButtonTypeSystem];
    if (icon) [b setImage:[UIImage systemImageNamed:icon] forState:UIControlStateNormal];
    else [b setTitle:title forState:UIControlStateNormal];
    b.accessibilityLabel=title; b.tintColor=mint();
    if (action) [b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    else b.showsMenuAsPrimaryAction=YES;
    return b;
}
- (void)show:(NSString *)s {
    self.toast.text=s; self.toast.hidden=NO; self.toastUntil=CACurrentMediaTime()+2.5;
}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title=self.url.lastPathComponent; self.view.backgroundColor=UIColor.blackColor;
    self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(close)];
    self.temp=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    self.surface=[VideoSurface layer]; self.surface.opaque=YES;
    [self.view.layer addSublayer:self.surface];
    self.toast=[UILabel new]; self.toast.textAlignment=NSTextAlignmentCenter; self.toast.numberOfLines=3;
    self.toast.backgroundColor=[UIColor colorWithWhite:0 alpha:0.7]; self.toast.textColor=UIColor.whiteColor;
    self.toast.font=[UIFont boldSystemFontOfSize:15]; self.toast.layer.cornerRadius=12; self.toast.clipsToBounds=YES;
    [self.view addSubview:self.toast]; [self show:@"正在打开…"];
    self.controls=[UIView new]; self.controls.backgroundColor=[UIColor colorWithWhite:0 alpha:0.76];
    [self.view addSubview:self.controls];
    self.clock=[UILabel new]; self.status=[UILabel new];
    for (UILabel *label in @[self.clock,self.status]) {
        label.textColor=UIColor.whiteColor; label.font=[UIFont monospacedDigitSystemFontOfSize:12 weight:UIFontWeightMedium];
        label.adjustsFontSizeToFitWidth=YES; [self.controls addSubview:label];
    }
    self.status.textColor=mint(); self.status.textAlignment=NSTextAlignmentRight;
    self.bar=[WhiteBar new]; self.bar.source=self.stream; self.bar.backgroundColor=UIColor.clearColor;
    [self.bar addTarget:self action:@selector(slide) forControlEvents:UIControlEventValueChanged]; [self.controls addSubview:self.bar];
    self.toggle=[self button:@"pause.fill" label:@"暂停或播放" action:@selector(playPause)];
    self.rate=[defaults() doubleForKey:@"speed"]?:1;
    self.speed=[self button:nil label:@"1×" action:NULL];
    self.tracks=[self button:@"captions.bubble" label:@"字幕与音轨" action:NULL];
    self.episodes=[self button:@"list.bullet" label:@"选集" action:NULL];
    self.episodes.enabled=self.stream.siblings.count>0;
    NSArray *buttons=@[[self button:@"gobackward.10" label:@"退后十秒" action:@selector(backTen)],self.toggle,
                       [self button:@"goforward.10" label:@"前进十秒" action:@selector(nextTen)],self.speed,self.tracks,self.episodes];
    UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:buttons]; stack.tag=77;
    stack.distribution=UIStackViewDistributionFillEqually; [self.controls addSubview:stack];
    [self menus];
    for (UIGestureRecognizer *g in @[[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(tap)],
          [[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(swipe:)],
          [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(hold:)]]) {
        g.delegate=self; [self.view addGestureRecognizer:g];
    }
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(background:) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(foreground:) name:UIApplicationWillEnterForegroundNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(interruption:) name:AVAudioSessionInterruptionNotification object:nil];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect b=self.view.bounds; UIEdgeInsets e=self.view.safeAreaInsets;
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    self.surface.frame=b; CGFloat scale=UIScreen.mainScreen.scale;
    self.surface.contentsScale=scale; self.surface.drawableSize=CGSizeMake(b.size.width*scale,b.size.height*scale);
    [CATransaction commit];
    CGFloat w=b.size.width-e.left-e.right;
    self.controls.frame=CGRectMake(e.left,b.size.height-e.bottom-110,w,110);
    self.clock.frame=CGRectMake(18,4,w*0.54-18,20); self.status.frame=CGRectMake(w*0.54,4,w*0.46-18,20);
    self.bar.frame=CGRectMake(10,23,w-20,37); [self.bar setNeedsDisplay];
    [self.controls viewWithTag:77].frame=CGRectMake(8,59,w-16,48);
    self.toast.frame=CGRectMake(e.left+20,(b.size.height-68)/2,w-40,68);
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (self.timer || self.closed) return;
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
    self.toastUntil=DBL_MAX; [self visible:YES];
}
- (void)start {
    _mpv=mpv_create();
    if (!_mpv) { [self failure:@"无法启动 libmpv。"]; return; }
    int64_t wid=(int64_t)(__bridge void *)self.surface;
    mpv_set_option(_mpv,"wid",MPV_FORMAT_INT64,&wid);
    NSDictionary *opts=@{@"vo":@"gpu-next",@"gpu-api":@"vulkan",@"gpu-context":@"moltenvk",
                         @"hwdec":@"videotoolbox",@"config":@"no",@"load-scripts":@"no",
                         @"sub-auto":@"no",@"audio-file-auto":@"no",@"autoload-files":@"no",
                         @"ytdl":@"no",@"osc":@"no",@"input-default-bindings":@"no",
                         @"keep-open":@"yes",@"idle":@"yes",@"cache":@"yes",@"demuxer-max-bytes":@"32MiB",
                         @"demuxer-max-back-bytes":@"12MiB",@"demuxer-readahead-secs":@"10",
                         @"slang":@"zh,chi,zho,chs,cht",@"sub-font":@"PingFang SC",@"sub-font-size":@"43",
                         @"speed":[NSString stringWithFormat:@"%g",self.rate]};
    for (NSString *k in opts) mpv_set_option_string(_mpv,k.UTF8String,[opts[k] UTF8String]);
    NSDictionary *last=[defaults() dictionaryForKey:@"resume"];
    if (self.libraryID && [last[@"key"] isEqual:self.libraryID] && [last[@"url"] isEqual:self.url.absoluteString])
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
    mpv_observe_property(_mpv,6,"hwdec-current",MPV_FORMAT_STRING);
    NSString *path=self.stream?self.stream.token:self.url.path;
    const char *cmd[]={"loadfile",path.UTF8String,"replace",NULL};
    if (mpv_command_async(_mpv,0,cmd)<0) [self failure:@"无法载入文件。"];
    [self.stream index]; [self.stream warm];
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
            [self menus]; [self subtitles];
        }
        if (ev->event_id==MPV_EVENT_END_FILE && ((mpv_event_end_file *)ev->data)->reason==MPV_END_FILE_REASON_ERROR)
            [self failure:self.stream.problem?:@"播放失败，请检查媒体编码、网络和缓存是否完整。"];
        if (ev->event_id!=MPV_EVENT_PROPERTY_CHANGE) continue;
        mpv_event_property *p=ev->data;
        if (!p || !p->data || p->format==MPV_FORMAT_NONE) continue;
        if (ev->reply_userdata==1 && isfinite(*(double *)p->data)) self.position=*(double *)p->data;
        if (ev->reply_userdata==2 && isfinite(*(double *)p->data)) self.duration=*(double *)p->data;
        if (ev->reply_userdata==3) {
            self.paused=*(int *)p->data;
            [self.toggle setImage:[UIImage systemImageNamed:self.paused?@"play.fill":@"pause.fill"] forState:UIControlStateNormal];
            if (self.paused) [self visible:YES];
        }
        if (ev->reply_userdata==4) self.ended=*(int *)p->data;
        if (ev->reply_userdata==5 && self.loaded) [self menus];
    }
    if (!self.loaded) return;
    if (!self.paused && !self.swiping && !self.bar.tracking && now-self.lastTouch>4 && !self.controls.hidden) [self visible:NO];
    if (self.ticks++%8==0) [self.stream snapshot];
    if (self.ticks%28==0) [self record];
    if (!self.swiping && !self.bar.tracking) self.bar.now=self.position;
    self.bar.duration=self.duration;
    [self.bar setNeedsDisplay];
    self.clock.text=[NSString stringWithFormat:@"%@ / %@",kpTime(self.bar.now),kpTime(self.duration)];
    if (self.stream.persistent) {
        self.status.text=self.stream.saved==self.stream.total?@"全片已缓存":
            [NSString stringWithFormat:@"已缓存 %.0f MB",self.stream.saved/1048576.0];
    } else self.status.text=self.stream?@"在线播放":@"本地播放";
}
- (void)visible:(BOOL)yes {
    self.controls.hidden=!yes; self.navigationController.navigationBarHidden=!yes;
    self.lastTouch=CACurrentMediaTime();
}
- (BOOL)gestureRecognizer:(UIGestureRecognizer *)gesture shouldReceiveTouch:(UITouch *)touch {
    return ![touch.view isDescendantOfView:self.controls];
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
    if (pan.state==UIGestureRecognizerStateBegan) { self.swipeStart=self.position; self.swiping=YES; [self visible:YES]; }
    double delta=[pan translationInView:self.view].x/self.view.bounds.size.width*MIN(180,self.duration);
    self.bar.now=MIN(self.duration,MAX(0,self.swipeStart+delta));
    if (pan.state>=UIGestureRecognizerStateEnded) {
        if (pan.state==UIGestureRecognizerStateEnded) [self slide];
        self.swiping=NO;
    }
}
- (void)hold:(UILongPressGestureRecognizer *)g {
    if (g.state==UIGestureRecognizerStateBegan) { [self set:"speed" value:@"2"]; [self show:@"临时 2×"]; }
    if (g.state>=UIGestureRecognizerStateEnded) { [self set:"speed" value:[@(self.rate) stringValue]]; self.toast.hidden=YES; }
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
    [self.speed setTitle:[NSString stringWithFormat:@"%g×",self.rate] forState:UIControlStateNormal];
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
            [tracks addObject:[UIAction actionWithTitle:title image:nil identifier:nil handler:^(UIAction *action) {
                [weak set:audio?"aid":"sid" value:trackID];
            }]];
        }
        NSString *hw=[self property:@"hwdec-current"];
        [tracks addObject:[UIAction actionWithTitle:[hw hasPrefix:@"videotoolbox"]?@"切换到软解":@"尝试硬解" image:nil identifier:nil handler:^(UIAction *a) {
            [weak set:"hwdec" value:[hw hasPrefix:@"videotoolbox"]?@"no":@"videotoolbox"];
        }]];
    }
    self.tracks.menu=[UIMenu menuWithTitle:@"字幕与音轨" children:tracks];
    NSMutableArray *episodes=[NSMutableArray array];
    for (NSURL *url in self.stream.siblings) if (kpMedia(url)) {
        UIAction *a=[UIAction actionWithTitle:url.lastPathComponent image:nil identifier:nil handler:^(UIAction *action) { [weak switchTo:url]; }];
        if ([url isEqual:self.url]) a.state=UIMenuElementStateOn;
        [episodes addObject:a];
    }
    self.episodes.menu=[UIMenu menuWithTitle:@"同目录选集" children:episodes];
}
- (void)record {
    if (!self.libraryID || self.position<2 || self.duration<=0) return;
    if (self.ended || self.position>=self.duration-2) [defaults() removeObjectForKey:@"resume"];
    else [defaults() setObject:@{@"url":self.url.absoluteString,@"key":self.libraryID,@"seconds":@(self.position),@"total":@(self.duration)} forKey:@"resume"];
}
- (void)background:(NSNotification *)n { [self set:"pause" value:@"yes"]; [self set:"vid" value:@"no"]; [self record]; }
- (void)foreground:(NSNotification *)n { [self set:"vid" value:@"auto"]; }
- (void)interruption:(NSNotification *)n {
    if ([n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue]==AVAudioSessionInterruptionTypeBegan) [self set:"pause" value:@"yes"];
}
- (void)switchTo:(NSURL *)url {
    if ([url isEqual:self.url]) return;
    Watch *next=[Watch new]; next.url=url; next.libraryID=self.libraryID;
    Source *s=[Source new]; s.url=url; s.root=self.stream.root; s.auth=self.stream.auth;
    s.libraryID=self.libraryID; s.siblings=self.stream.siblings; next.stream=s;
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
