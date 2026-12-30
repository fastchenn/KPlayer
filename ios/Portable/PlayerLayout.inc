- (BOOL)prefersStatusBarHidden { return self.fullscreen; }
- (BOOL)prefersHomeIndicatorAutoHidden { return self.fullscreen; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return self.fullscreen?UIInterfaceOrientationMaskLandscape:UIInterfaceOrientationMaskAllButUpsideDown;
}
- (void)orient:(UIInterfaceOrientationMask)mask {
    [self setNeedsUpdateOfSupportedInterfaceOrientations];
    [self.navigationController setNeedsUpdateOfSupportedInterfaceOrientations];
    UIWindowSceneGeometryPreferencesIOS *preferences=[[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:mask];
    [self.view.window.windowScene requestGeometryUpdateWithPreferences:preferences errorHandler:^(NSError *err) {
        // Split-screen or a fixed device orientation can reject a request.
        // The compact two-row layout still exposes every control.
    }];
}
- (void)expand {
    if (self.locked) return;
    if (!self.fullscreen) self.originalOrientation=self.view.window.windowScene.interfaceOrientation;
    self.fullscreen=!self.fullscreen;
    [self orient:self.fullscreen?UIInterfaceOrientationMaskLandscape:(UIInterfaceOrientationIsLandscape(self.originalOrientation)?UIInterfaceOrientationMaskLandscape:UIInterfaceOrientationMaskPortrait)];
    [self setNeedsStatusBarAppearanceUpdate]; [self setNeedsUpdateOfHomeIndicatorAutoHidden];
    [self visible:YES]; [self.view setNeedsLayout];
}
- (void)toggleLock {
    self.locked=!self.locked;
    [self visible:!self.locked]; [self.view setNeedsLayout];
}
- (void)show:(NSString *)s {
    self.toast.text=s; self.toast.hidden=NO; self.toastUntil=CACurrentMediaTime()+2.5;
}
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor=rgb(0x080D0B);
    self.temp=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    self.surface=[VideoSurface layer]; self.surface.opaque=YES;
    if (!self.demo) [self.view.layer addSublayer:self.surface];
    self.preview=tile(self.view,CGRectZero,nil,0); self.preview.hidden=!self.demo;
    self.header=tile(self.view,CGRectZero,nil,0); self.controls=tile(self.view,CGRectZero,nil,24);
    self.controls.layer.maskedCorners=kCALayerMinXMinYCorner|kCALayerMaxXMinYCorner;
    self.topShade=gradient(self.header,@[(id)[UIColor.blackColor colorWithAlphaComponent:.75].CGColor,(id)UIColor.clearColor.CGColor],NO);
    self.bottomShade=gradient(self.controls,@[(id)UIColor.clearColor.CGColor,(id)[UIColor.blackColor colorWithAlphaComponent:.9].CGColor],NO);
    self.topInfo=tile(self.header,CGRectZero,nil,0);
    self.meta=tile(self.controls,CGRectZero,nil,0);
    self.clock=caption(self.controls,@"00:00",11,CGRectZero);
    self.endTime=caption(self.controls,@"--:--",11,CGRectZero); self.endTime.textAlignment=NSTextAlignmentRight;
    self.status=label(self.controls,@"缓存速度 0 B/s",11,0,UIColor.whiteColor,CGRectZero);
    self.status.numberOfLines=2;
    self.bar=[WhiteBar new]; self.bar.source=self.stream; self.bar.backgroundColor=UIColor.clearColor;
    [self.bar addTarget:self action:@selector(slide) forControlEvents:UIControlEventValueChanged]; [self.controls addSubview:self.bar];
    self.divider=tile(self.controls,CGRectZero,rule(),0);
    __weak Watch *weak=self; UIView *p=self.controls;
    self.rewindButton=iconButton(p,CGRectZero,@"replay_10",24,mint(),@"后退十秒",^{[weak backTen];});
    self.advanceButton=iconButton(p,CGRectZero,@"forward_10",24,mint(),@"前进十秒",^{[weak nextTen];});
    self.toggle=iconButton(p,CGRectZero,@"play_arrow",30,rgb(0x10372A),@"播放",^{[weak playPause];});
    self.toggle.backgroundColor=mint();
    self.rate=[defaults() doubleForKey:@"speed"]?:1;
    self.speed=hit(p,CGRectZero,@"倍速",nil); self.tracks=hit(p,CGRectZero,@"字幕",nil); self.audio=hit(p,CGRectZero,@"音轨",nil);
    for (UIButton *b in @[self.speed,self.tracks,self.audio]) {
        b.showsMenuAsPrimaryAction=YES;
        [b addAction:[UIAction actionWithHandler:^(UIAction *a){weak.lastTouch=CACurrentMediaTime();}] forControlEvents:UIControlEventTouchDown];
    }
    self.episodes=iconButton(p,CGRectZero,@"playlist_play",24,mint(),@"选集",^{ [weak showEpisodes]; });
    self.expandButton=iconButton(p,CGRectZero,@"fullscreen",24,mint(),@"全屏播放",^{ [weak expand]; });
    self.lockButton=iconButton(p,CGRectZero,@"lock_open",24,mint(),@"锁定播放控件",^{ [weak toggleLock]; });
    self.lockButton.layer.cornerRadius=24;
    self.toast=label(self.view,@"正在打开视频…",15,UIFontWeightMedium,UIColor.whiteColor,CGRectZero);
    self.toast.textAlignment=NSTextAlignmentCenter; self.toast.numberOfLines=3; self.toast.hidden=self.demo;
    self.toast.backgroundColor=[UIColor colorWithWhite:0 alpha:.55]; self.toast.layer.cornerRadius=12; self.toast.clipsToBounds=YES;
    self.retry=textButton(self.view,CGRectZero,@"重试",YES,^{ [weak restart:weak.url]; }); self.retry.hidden=YES;
    self.gestureLabel=label(self.view,@"",14,UIFontWeightMedium,mint(),CGRectZero);
    self.gestureLabel.textAlignment=NSTextAlignmentCenter; self.gestureLabel.hidden=YES;
    self.gestureLabel.shadowColor=[UIColor.blackColor colorWithAlphaComponent:.85]; self.gestureLabel.shadowOffset=CGSizeMake(0,1);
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
- (void)previewVideo:(CGRect)video {
    UIView *v=self.preview; wipe(v);
    CGFloat w=video.size.width,h=video.size.height;
    BOOL compact=w>h && h<210;
    v.frame=video; v.clipsToBounds=YES;
    UIView *shade=tile(v,box(0,(h-w*9/16)/2,w,w*9/16),nil,0);
    CAGradientLayer *g=gradient(shade,@[(id)rgb(0x1F352B).CGColor,(id)rgb(0x0D1712).CGColor],NO);
    g.type=kCAGradientLayerRadial; g.startPoint=CGPointMake(.5,.5); g.endPoint=CGPointMake(1,1);
    CGFloat d=compact?44:70, glyphWidth=compact?27:40;
    CGFloat y=MAX(0,(h-(d+90))/2);
    tile(v,box((w-d)/2,y,d,d),[mint() colorWithAlphaComponent:.09],d/2);
    glyph(v,@"play_arrow",glyphWidth,mint(),(w-glyphWidth)/2,y+(d-glyphWidth)/2);
    if (h>=d+38) label(v,@"播放界面预览",17,UIFontWeightMedium,UIColor.whiteColor,box(0,y+d+14,w,24)).textAlignment=NSTextAlignmentCenter;
    if (h>=d+70) paragraph(v,@"这是离线示例，没有可播放的视频。请添加自己的 WebDAV 连接。",12,muted(),MAX(24,(w-332)/2),y+d+46,MIN(w-48,332)).textAlignment=NSTextAlignmentCenter;
}
- (void)layoutOptions:(CGFloat)x y:(CGFloat)y width:(CGFloat)available {
    CGFloat segment=available/3; BOOL show=segment>=61;
    NSArray *labels=@[[NSString stringWithFormat:@"%@×",@(self.rate)],@"音轨",@"字幕"];
    NSArray *buttons=@[self.speed,self.audio,self.tracks];
    NSArray *icons=@[@"speed",@"audiotrack",@"subtitles"];
    for (NSUInteger i=0;i<3;i++) {
        UIButton *b=buttons[i]; b.frame=box(x+i*segment,y,segment,48);
        [b setImage:md(icons[i],show?17:22) forState:UIControlStateNormal];
        [b setTitle:show?labels[i]:nil forState:UIControlStateNormal];
        b.titleLabel.font=font(14,UIFontWeightMedium); b.titleLabel.adjustsFontSizeToFitWidth=YES;
        b.titleEdgeInsets=UIEdgeInsetsMake(0,show?4:0,0,0);
    }
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect bounds=self.view.bounds; UIEdgeInsets inset=self.view.safeAreaInsets;
    CGFloat W=bounds.size.width,H=bounds.size.height,w=W-inset.left-inset.right;
    BOOL full=self.fullscreen,land=W>H,compact=full||land,wide=w-40>=640;
    CGFloat padding=full?20:(w<360?12:24),inner=w-2*padding;
    CGFloat panelHeight=full?(wide?116:164):land?174:322;
    CGFloat top=full?0:inset.top+64;
    if (!full) panelHeight=MIN(panelHeight,H-inset.bottom-top-40);
    CGFloat bottom=H-inset.bottom-panelHeight;
    CGRect video=full?bounds:box(inset.left,top,w,bottom-top);
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    self.surface.frame=video; CGFloat scale=UIScreen.mainScreen.scale;
    self.surface.contentsScale=scale; self.surface.drawableSize=CGSizeMake(video.size.width*scale,video.size.height*scale);
    self.header.frame=box(0,0,W,inset.top+64);
    self.controls.frame=box(0,bottom,W,panelHeight+inset.bottom);
    self.controls.layer.cornerRadius=full?0:24;
    self.controls.backgroundColor=full?UIColor.clearColor:panel();
    self.topShade.frame=self.header.bounds; self.topShade.hidden=!full;
    self.bottomShade.frame=self.controls.bounds; self.bottomShade.hidden=!full||self.locked;
    [CATransaction commit];
    if (self.demo) [self previewVideo:video];
    self.toast.frame=box(inset.left+22,CGRectGetMidY(video)-36,w-44,64);
    self.retry.frame=box(W/2-48,CGRectGetMidY(video)+30,96,40);
    self.gestureLabel.frame=box(inset.left,inset.top+36,w,30);
    self.topInfo.frame=box(inset.left,inset.top,w,64); wipe(self.topInfo);
    __weak Watch *weak=self;
    iconButton(self.topInfo,box(4,8,48,48),@"arrow_back",24,mint(),full?@"退出全屏":@"返回目录",^{
        if (weak.fullscreen) [weak expand]; else [weak close];
    });
    if (full) label(self.topInfo,self.url.lastPathComponent,15,0,UIColor.whiteColor,box(56,0,w*.56-58,64));
    else {
        label(self.topInfo,self.url.lastPathComponent,15,0,UIColor.whiteColor,box(64,10,w-132,25));
        caption(self.topInfo,self.serverName,11,box(64,35,w-132,18)); rightTag(self.topInfo,@"mpv",mint(),w-16,21);
    }
    CGFloat left=inset.left+padding,right=left+inner;
    self.meta.hidden=compact;
    if (!compact) {
        wipe(self.meta); self.meta.frame=box(left,22,inner,49);
        label(self.meta,self.url.lastPathComponent.stringByDeletingPathExtension,16,UIFontWeightSemibold,UIColor.whiteColor,box(0,0,inner-76,24));
        rightTag(self.meta,self.demo?@"示例":self.stream?@"WebDAV":@"本地",self.demo?warm():mint(),inner,1);
        self.fileInfo=caption(self.meta,@"",11,box(0,30,inner,18)); [self updateFileInfo];
    }
    CGFloat progress=full?8:land?3:86;
    self.bar.frame=box(left,progress,inner,full?28:36); [self.bar setNeedsDisplay];
    CGFloat timers=progress+(full?28:36);
    self.clock.frame=box(left,timers,inner/2,16); self.endTime.frame=box(left+inner/2,timers,inner/2,16);
    UIView *dest=full?self.header:self.controls;
    if (self.status.superview!=dest) [dest addSubview:self.status];
    self.status.textAlignment=full?NSTextAlignmentRight:NSTextAlignmentLeft;
    self.status.frame=full?box(inset.left+w*.56,inset.top,w*.44-16,64):box(left,timers+4+16,inner,land?16:28);
    CGFloat cy=full?panelHeight-32:land?94:207;
    CGFloat d=compact?44:58,DX=d/2+24+(compact?12:26);
    self.toggle.frame=box(W/2-d/2,cy-d/2,d,d); self.toggle.layer.cornerRadius=d/2;
    self.rewindButton.frame=box(W/2-DX-24,cy-24,48,48);
    self.advanceButton.frame=box(W/2+DX-24,cy-24,48,48);
    self.divider.hidden=compact; self.divider.frame=box(left,244,inner,1);
    CGFloat opt=full?(wide?panelHeight-56:panelHeight-104):land?118:248;
    CGFloat available=full?MIN(inner-144,wide?MIN(228,inner/2-88):228):inner-96;
    [self layoutOptions:left y:opt width:available];
    self.lockButton.frame=box(right-144,opt,48,48);
    self.episodes.frame=box(right-96,opt,48,48); self.expandButton.frame=box(right-48,opt,48,48);
    [self.expandButton setImage:md(full?@"fullscreen_exit":@"fullscreen",24) forState:UIControlStateNormal];
    self.expandButton.accessibilityLabel=full?@"退出全屏":@"全屏播放";
    self.lockButton.hidden=!full;
    self.lockButton.backgroundColor=self.locked?[UIColor.blackColor colorWithAlphaComponent:.65]:UIColor.clearColor;
    [self.lockButton setImage:md(self.locked?@"lock":@"lock_open",24) forState:UIControlStateNormal];
    self.lockButton.accessibilityLabel=self.locked?@"解锁播放控件":@"锁定播放控件";
    for (UIView *v in @[self.bar,self.clock,self.endTime,self.toggle,self.advanceButton,self.rewindButton,self.speed,self.audio,self.tracks,self.episodes,self.expandButton,self.status]) v.hidden=self.locked;
    [self updateState];
}
- (void)updateFileInfo {
    NSNumber *size=self.stream.total>0?@(self.stream.total):self.sizes[self.url];
    self.fileInfo.text=[NSString stringWithFormat:@"%@  ·  %@",self.url.pathExtension.uppercaseString,sizeLabel(size)];
}
- (void)updateState {
    BOOL ready=self.loaded && self.retry.hidden;
    for (UIButton *b in @[self.toggle,self.speed,self.audio,self.tracks,self.advanceButton,self.rewindButton]) {
        b.enabled=ready; b.alpha=ready?1:.38;
    }
    self.bar.enabled=ready && self.duration>0;
    self.episodes.enabled=self.demo||self.stream; self.episodes.alpha=self.episodes.enabled?1:.38;
    [self.toggle setImage:md(self.paused||self.ended||!ready?@"play_arrow":@"pause",30) forState:UIControlStateNormal];
    self.toggle.accessibilityLabel=self.paused||self.ended?@"播放":@"暂停";
}
- (void)updateStatus {
    double now=CACurrentMediaTime();
    if (now-self.sampleTime>=1) {
        long long bytes=self.stream.received;
        self.bytesPerSecond=(bytes-self.lastBytes)/MAX(.1,now-self.sampleTime);
        self.lastBytes=bytes; self.sampleTime=now;
    }
    self.clock.text=displayTime(self.bar.now); self.endTime.text=displayTime(self.duration>0?self.duration:-1);
    NSString *rate=[NSString stringWithFormat:@"缓存速度 %@/s",sizeLabel(@(self.bytesPerSecond))];
    if (self.stream.persistent) rate=[rate stringByAppendingFormat:@" · 已存 %@%@",sizeLabel(@(self.stream.saved)),self.stream.total>0&&self.stream.total==self.stream.saved?@" · 全片已缓存":@""];
    self.status.text=rate; [self updateFileInfo];
}
