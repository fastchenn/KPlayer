// Home, settings tab. Rows keep the Android content padding and separators.
- (CGFloat)section:(NSString *)name y:(CGFloat)y width:(CGFloat)w {
    label(self.scroll,name,14,UIFontWeightSemibold,ink(),box(20,y,w,44)); return y+44;
}
- (CGFloat)preference:(UIView *)parent y:(CGFloat)y title:(NSString *)name subtitle:(NSString *)sub key:(NSString *)key {
    CGFloat w=parent.bounds.size.width;
    CGFloat h=MAX(68,54+lines(sub,11,w-108));
    label(parent,name,14,UIFontWeightMedium,ink(),box(20,y+14,w-108,20));
    paragraph(parent,sub,11,muted(),20,y+38,w-108);
    BOOL checked=![defaults() boolForKey:key];
    UIButton *b=hit(parent,box(w-80,y+(h-48)/2,68,48),name,nil);
    UIView *track=tile(b,box(8,8,52,32),nil,16);
    track.userInteractionEnabled=NO;
    UIView *knob=tile(track,CGRectZero,nil,12);
    __weak UIButton *weakButton=b;
    void (^draw)(BOOL)=^(BOOL on) {
        track.backgroundColor=on?mint():rgb(0x25322B); track.layer.borderWidth=on?0:2; track.layer.borderColor=kpOutline().CGColor;
        knob.frame=on?box(24,4,24,24):box(8,8,16,16); knob.layer.cornerRadius=on?12:8;
        knob.backgroundColor=on?rgb(0x10372A):kpOutline(); weakButton.accessibilityValue=on?@"开":@"关";
    };
    draw(checked);
    [b addAction:[UIAction actionWithHandler:^(UIAction *action) {
        BOOL on=[defaults() boolForKey:key]; [defaults() setBool:!on forKey:key];
        [UIView animateWithDuration:.18 animations:^{ draw(on); }];
    }] forControlEvents:UIControlEventTouchUpInside];
    return y+h;
}
- (void)cacheRow:(UIView *)v y:(CGFloat)y key:(NSString *)key {
    BOOL total=[key isEqual:@"capacity"];
    NSString *title=total?@"缓存总大小":@"预缓存大小"; CGFloat w=v.bounds.size.width;
    tile(v,box(20,y,w-40,1),rule(),0);
    label(v,title,14,0,ink(),box(20,y,w-130,64));
    CGFloat selected=(total?kpQuota():kpWindow())/KPG;
    UILabel *value=caption(v,selected?[NSString stringWithFormat:@"%.0f GB",selected]:@"无上限",14,box(w-130,y,82,64));
    value.textAlignment=NSTextAlignmentRight; glyph(v,@"unfold_more",20,muted(),w-40,y+22);
    UIButton *button=hit(v,box(0,y,w,64),title,nil); button.accessibilityValue=value.text;
    NSMutableArray *actions=[NSMutableArray array]; __weak Home *weak=self;
    for (NSNumber *n in total?@[@1,@2,@5,@10,@20,@50]:@[@1,@2,@5,@0]) {
        UIAction *action=[UIAction actionWithTitle:n.intValue?[NSString stringWithFormat:@"%@ GB",n]:@"无上限" image:nil identifier:nil handler:^(UIAction *a) {
            [defaults() setObject:n forKey:key];
            if (total) dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
                [[BlockStore shared] trim]; dispatch_async(dispatch_get_main_queue(),^{ [weak refreshUsage]; });
            });
            [weak remember]; [weak displayPage];
        }];
        if (n.intValue==selected) action.state=UIMenuElementStateOn;
        [actions addObject:action];
    }
    button.menu=[UIMenu menuWithTitle:total?@"选择缓存容量":@"选择预缓存大小" children:actions];
    button.showsMenuAsPrimaryAction=YES;
}
- (void)refreshUsage {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        BlockStore *store=[BlockStore shared]; long long bytes;
        @synchronized(store) { bytes=store.bytes; }
        dispatch_async(dispatch_get_main_queue(),^{ self.usage.text=sizeLabel(@(bytes)); });
    });
}
- (void)clearCache {
    confirm(self,@"清除播放缓存？",[NSString stringWithFormat:@"将清除 %@ 已缓存的视频数据，再次播放时会重新下载。",self.usage.text],@"清除",^{
        self.usage.text=@"处理中…";
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            [[BlockStore shared] clearPrefix:kpRoot()];
            dispatch_async(dispatch_get_main_queue(),^{ [self refreshUsage]; });
        });
    });
}
- (void)licenses {
    NSString *body=@"K Player · GPL-3.0-or-later\n\nMPVKit 1.1.1 · LGPL-3.0\nlibmpv 0.42.0 · FFmpeg 9.1\nlibass 0.17.5 · MoltenVK\n\nMaterial Icons © Google · Apache License 2.0\n\n应用许可及图标许可随安装包提供。";
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"开源组件" message:body preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"组件来源" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){openLink(@"https://github.com/fastchenn/KPlayer/blob/ios/unsigned-preview/ios/Portable/frameworks.lock");}]];
    [a addAction:[UIAlertAction actionWithTitle:@"关闭" style:UIAlertActionStyleCancel handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}
- (CGFloat)settings:(CGFloat)width {
    CGFloat w=width-40; UIView *s=self.scroll; __weak Home *weak=self;
    CGFloat y=[self section:@"播放内核" y:8 width:w];
    UIView *v=tile(s,box(20,y,w,84),panel(),20);
    tile(v,box(20,20,44,44),[mint() colorWithAlphaComponent:.1],14);
    glyph(v,@"memory",24,mint(),30,30);
    label(v,@"mpv",17,UIFontWeightSemibold,ink(),box(78,19,w-150,23));
    caption(v,@"默认内核 · libmpv",12,box(78,46,w-146,18));
    rightTag(v,@"首版",mint(),w-20,31);
    y=[self section:@"播放偏好" y:y+100 width:w];
    v=tile(s,box(20,y,w,150),panel(),20);
    CGFloat h=[self preference:v y:0 title:@"优先硬件解码" subtitle:@"支持时优先使用设备解码器" key:@"softwareOnly"];
    tile(v,box(20,h,w-40,1),rule(),0);
    h=[self preference:v y:h+1 title:@"记住播放位置" subtitle:@"从媒体库打开视频时继续上次进度；观看记录始终保存" key:@"noResume"];
    v.frame=box(20,y,w,h); y+=h+12;
    UILabel *hint=paragraph(s,@"硬件解码偏好将在下次打开视频时生效。",11,muted(),24,y,w-8);
    y=[self section:@"播放缓存" y:CGRectGetMaxY(hint.frame)+12 width:w];
    v=tile(s,box(20,y,w,260),panel(),20);
    h=[self preference:v y:0 title:@"启用播放缓存" subtitle:@"从播放位置向后预缓存，退出后保留" key:@"noCache"];
    [self cacheRow:v y:h key:@"capacity"]; [self cacheRow:v y:h+64 key:@"window"]; h+=128;
    tile(v,box(20,h,w-40,1),rule(),0);
    label(v,@"清除缓存",14,0,ink(),box(20,h,112,64)); glyph(v,@"chevron_right",20,muted(),w-40,h+22);
    self.usage=caption(v,@"正在统计…",14,box(120,h,w-168,64)); self.usage.textAlignment=NSTextAlignmentRight;
    [self refreshUsage]; hit(v,box(0,h,w,64),@"清除缓存",^{ [weak clearCache]; });
    v.frame=box(20,y,w,h+64); y+=h+76;
    hint=paragraph(s,@"预缓存从当前播放位置向后计算，无上限时缓存到片尾，均受缓存总容量限制。空间不足时淘汰最久未使用的缓存。关闭后保留已有缓存。",11,muted(),24,y,w-8);
    y=[self section:@"首页文案" y:CGRectGetMaxY(hint.frame)+12 width:w];
    v=tile(s,box(20,y,w,104),panel(),20);
    label(v,@"修改首页文字",14,UIFontWeightMedium,ink(),box(20,20,w-68,20));
    caption(v,[NSString stringWithFormat:@"%@ / %@",homeCopy()[0],homeCopy()[1]],12,box(20,46,w-68,18));
    caption(v,@"仅修改内容，保留原有两行标题与文字样式",11,box(20,68,w-68,16));
    glyph(v,@"chevron_right",20,muted(),w-40,42);
    hit(v,v.bounds,@"修改首页文字",^{ [weak editor:nil copyMode:YES]; });
    y=[self section:@"关于" y:y+116 width:w]; v=tile(s,box(20,y,w,216),panel(),20);
    label(v,@"K Player",15,UIFontWeightMedium,ink(),box(20,20,w-114,21));
    caption(v,@"自己的收藏，自己的播放器。",12,box(20,47,w-104,18));
    UILabel *ver=caption(v,[NSString stringWithFormat:@"%@\nmpv 测试版",[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"]],11,box(w-94,20,74,44));
    ver.numberOfLines=2; ver.textAlignment=NSTextAlignmentRight;
    tile(v,box(20,85,w-40,1),rule(),0);
    NSString *repo=@"https://github.com/fastchenn/KPlayer";
    label(v,@"GitHub 仓库",14,0,ink(),box(20,106,w-68,20));
    caption(v,repo,12,box(20,132,w-62,18)).adjustsFontSizeToFitWidth=YES;
    glyph(v,@"open_in_new",20,muted(),w-40,118); hit(v,box(0,86,w,84),@"GitHub 仓库",^{openLink(repo);});
    textButton(v,box(10,166,126,44),@"开源组件与许可",NO,^{ [weak licenses]; });
    return y+216;
}
