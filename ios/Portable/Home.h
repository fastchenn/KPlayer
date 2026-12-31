@interface Home : UIViewController <UIDocumentPickerDelegate,UITableViewDataSource,UITableViewDelegate>
@property(nonatomic,strong) UIView *top,*tabs,*body;
@property(nonatomic,strong) UIScrollView *scroll;
@property(nonatomic,strong) UITableView *recentList;
@property(nonatomic,strong) NSArray *records;
@property(nonatomic,strong) UILabel *usage;
@property(nonatomic) CGRect previous;
@property(nonatomic) NSInteger page;
@property(nonatomic) CGPoint homeOffset,historyOffset,settingsOffset;
@end

@implementation Home
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor=dark();
    self.body=tile(self.view,CGRectZero,dark(),0);
    self.top=tile(self.view,CGRectZero,dark(),0);
    self.tabs=tile(self.view,CGRectZero,nil,32);
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(returnHome:) name:@"KPReturnHome" object:self];
}
- (void)returnHome:(NSNotification *)n { self.page=0; self.homeOffset=CGPointZero; }
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [self.navigationController setNavigationBarHidden:YES animated:NO];
    [self remember]; self.previous=CGRectZero; [self.view setNeedsLayout];
}
- (void)remember {
    if (!self.scroll) return;
    if (self.page==0) self.homeOffset=self.scroll.contentOffset;
    if (self.page==1) self.historyOffset=self.scroll.contentOffset;
    if (self.page==2) self.settingsOffset=self.scroll.contentOffset;
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=self.view.safeAreaLayoutGuide.layoutFrame;
    if (CGRectEqualToRect(self.previous,safe) || safe.size.width<1) return;
    self.previous=safe;
    CGFloat w=safe.size.width,bw=MIN(356,w-36);
    self.top.frame=box(safe.origin.x,safe.origin.y,w,64);
    self.body.frame=box(safe.origin.x,safe.origin.y+64,w,self.view.bounds.size.height-safe.origin.y-64);
    self.tabs.frame=box(CGRectGetMidX(safe)-bw/2,CGRectGetMaxY(safe)-74,bw,64);
    [self displayPage];
}
- (void)selectPage:(NSInteger)page {
    if (page==self.page) { [self.scroll setContentOffset:CGPointZero animated:YES]; return; }
    [self remember]; self.page=page; [self displayPage];
}
- (void)displayPage {
    __weak Home *weak=self;
    CGFloat w=self.body.bounds.size.width,bw=self.tabs.bounds.size.width;
    wipe(self.top); wipe(self.body); wipe(self.tabs);
    self.recentList=nil; self.usage=nil;
    label(self.top,@"K Player",22,UIFontWeightSemibold,ink(),box(16,0,w-130,64));
    rightTag(self.top,@"mpv",mint(),w-20,21);
    if (self.page==0) iconButton(self.top,box(w-118,8,48,48),@"folder_open",22,muted(),@"本地文件",^{ [weak local]; });
    self.tabs.layer.shadowColor=UIColor.blackColor.CGColor; self.tabs.layer.shadowOpacity=.38;
    self.tabs.layer.shadowOffset=CGSizeMake(0,5); self.tabs.layer.shadowRadius=10;
    UIVisualEffectView *blur=[[UIVisualEffectView alloc] initWithEffect:[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemUltraThinMaterialDark]];
    blur.frame=self.tabs.bounds; blur.layer.cornerRadius=32; blur.clipsToBounds=YES; blur.userInteractionEnabled=NO; [self.tabs addSubview:blur];
    UIView *glass=tile(self.tabs,self.tabs.bounds,nil,32);
    gradient(glass,@[(id)[rgb(0x39524A) colorWithAlphaComponent:.83].CGColor,(id)[rgb(0x1B2D27) colorWithAlphaComponent:.83].CGColor,(id)[rgb(0x182822) colorWithAlphaComponent:.83].CGColor],NO);
    edge(glass,[rgb(0xBEDACD) colorWithAlphaComponent:.32]);
    CGFloat tw=(bw-16)/3;
    for (int i=0;i<3;i++) {
        BOOL selected=self.page==i;
        NSString *title=@[@"媒体库",@"最近",@"设置"][i],*icon=@[@"video_library",@"history",@"settings"][i];
        UIColor *c=rgb(selected?0xDCF6EB:0xB9CAC3);
        UIButton *b=hit(glass,box(5+i*(tw+3),5,tw,54),title,^{ [weak selectPage:i]; });
        if (selected) {
            b.layer.cornerRadius=27; b.accessibilityTraits|=UIAccessibilityTraitSelected;
            gradient(b,@[(id)[mint() colorWithAlphaComponent:.23].CGColor,(id)[mint() colorWithAlphaComponent:.06].CGColor],NO);
            icon=[icon stringByAppendingString:@"_filled"];
        }
        CGFloat d=selected?25:23;
        glyph(b,icon,d,c,(tw-d)/2,6+(25-d)/2);
        label(b,title,11,selected?UIFontWeightSemibold:UIFontWeightMedium,c,box(0,31,tw,17)).textAlignment=NSTextAlignmentCenter;
    }
    if (self.page==1) { [self recent]; return; }
    UIScrollView *s=[[UIScrollView alloc] initWithFrame:self.body.bounds];
    s.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever; s.alwaysBounceVertical=YES;
    s.showsVerticalScrollIndicator=NO; [self.body addSubview:s]; self.scroll=s;
    CGFloat y=self.page==0?[self library:w]:[self settings:w];
    s.contentSize=CGSizeMake(w,y+108+self.view.safeAreaInsets.bottom);
    CGPoint offset=self.page==0?self.homeOffset:self.settingsOffset;
    s.contentOffset=CGPointMake(0,MAX(0,MIN(offset.y,s.contentSize.height-s.bounds.size.height)));
}
- (void)editor:(NSDictionary *)initial copyMode:(BOOL)copy {
    if (initial && [initial[@"basic"] boolValue] && !readAuth(initial[@"key"])) {
        notice(self,@"无法读取原连接的凭据，已保留原配置。请检查签名。"); return;
    }
    Editor *edit=[Editor new]; edit.initial=initial; edit.copyMode=copy;
    [self.navigationController pushViewController:edit animated:YES];
}
- (void)local {
    UIDocumentPickerViewController *picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
    picker.delegate=self; [self presentViewController:picker animated:YES completion:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    if (!urls.firstObject) return;
    dispatch_async(dispatch_get_main_queue(),^{ presentMedia(self,urls.firstObject,nil,@"本地文件",nil,nil,nil,nil,nil,NO,NO); });
}
- (void)browse:(NSDictionary *)item focus:(NSURL *)focus play:(BOOL)play {
    if (!item) { notice(self,@"原连接已移除或修改。"); return; }
    NSURL *root=[NSURL URLWithString:item[@"url"]];
    NSString *key=item[@"key"],*auth=[item[@"basic"] boolValue]?readAuth(key):nil;
    if ([item[@"basic"] boolValue] && !auth) { notice(self,@"钥匙串不可用，请检查签名。"); return; }
    if (focus && !inside(focus,root)) { notice(self,@"路径超出连接目录。"); return; }
    if (play) { presentMedia(self,focus,root,item[@"title"],auth,key,nil,nil,nil,NO,YES); return; }
    Browser *b=[Browser new]; b.root=root; b.folder=focus?focus.URLByDeletingLastPathComponent:root;
    b.key=key; b.auth=auth; b.focus=focus; b.demo=[item[@"demo"] boolValue]; b.libraryName=item[@"title"];
    [self.navigationController pushViewController:b animated:YES];
}
- (void)remove:(NSDictionary *)item {
    NSString *text=[NSString stringWithFormat:@"将从本机移除「%@」的连接配置和缓存。服务器上的文件不会改变。",item[@"title"]];
    confirm(self,@"移除连接？",text,@"移除",^{
        NSMutableArray *list=servers().mutableCopy; [list removeObject:item]; [defaults() setObject:list forKey:@"servers"];
        eraseConnection(item[@"key"]); [self remember]; [self displayPage];
    });
}
- (CGFloat)library:(CGFloat)width {
    __weak Home *weak=self;
    CGFloat w=width-40; UIView *s=self.scroll;
    UIView *hero=tile(s,box(20,0,w,270),nil,28);
    NSArray *copy=homeCopy();
    UILabel *kicker=label(hero,@"",10,UIFontWeightMedium,mint(),box(24,24,w-48,16));
    kicker.attributedText=[[NSAttributedString alloc] initWithString:@"YOUR PRIVATE CINEMA" attributes:@{NSKernAttributeName:@2}];
    for (int i=0;i<2;i++) label(hero,copy[i],29,UIFontWeightSemibold,ink(),box(24,58+41*i,w-48,41));
    UILabel *d=paragraph(hero,copy[2],13,rgb(0xB5CBBF),24,150,w-48);
    CGFloat y=CGRectGetMaxY(d.frame)+28;
    UIButton *add=textButton(hero,box(24,y,130,40),@"添加连接",YES,^{ [weak editor:nil copyMode:NO]; });
    [add setImage:md(@"add",18) forState:UIControlStateNormal]; add.tintColor=rgb(0x153C2D);
    add.titleLabel.font=font(14,UIFontWeightSemibold); [add setTitle:@" 添加连接" forState:UIControlStateNormal];
    y+=68; hero.frame=box(20,0,w,y);
    gradient(hero,@[(id)rgb(0x27483B).CGColor,(id)rgb(0x1A3028).CGColor],YES);
    NSArray *list=servers(); y+=12;
    label(s,@"我的连接",14,UIFontWeightSemibold,ink(),box(20,y,w,44));
    if (list.count) caption(s,[NSString stringWithFormat:@"%lu 个媒体源",(unsigned long)list.count],12,box(20,y,w,44)).textAlignment=NSTextAlignmentRight;
    y+=56;
    if (!list.count) {
        glyph(s,@"storage",32,muted(),width/2-16,y+16);
        label(s,@"还没有连接媒体库",15,0,ink(),box(20,y+60,w,22)).textAlignment=NSTextAlignmentCenter;
        caption(s,@"添加 NAS 或其他 WebDAV 服务",12,box(20,y+88,w,18)).textAlignment=NSTextAlignmentCenter;
        y+=134;
    }
    for (NSDictionary *item in list) {
        UIView *card=tile(s,box(20,y,w,107),panel(),20);
        tile(card,box(18,30,46,46),[mint() colorWithAlphaComponent:.1],14);
        glyph(card,@"dns",24,mint(),29,41);
        label(card,item[@"title"],16,UIFontWeightMedium,ink(),box(78,15,w-134,23));
        caption(card,[NSURL URLWithString:item[@"url"]].host,12,box(78,42,w-134,18));
        tag(card,@"WebDAV",mint(),78,67);
        hit(card,box(0,0,w-54,107),item[@"title"],^{ [weak browse:item focus:nil play:NO]; });
        UIButton *more=iconButton(card,box(w-54,29,48,48),@"more_vert",24,muted(),@"连接选项",nil);
        UIAction *edit=[UIAction actionWithTitle:@"编辑连接" image:nil identifier:nil handler:^(UIAction *a){ [weak editor:item copyMode:NO]; }];
        UIAction *remove=[UIAction actionWithTitle:@"移除连接" image:nil identifier:nil handler:^(UIAction *a){ [weak remove:item]; }];
        remove.attributes=UIMenuElementAttributesDestructive;
        more.menu=[UIMenu menuWithChildren:@[edit,remove]]; more.showsMenuAsPrimaryAction=YES; y+=119;
    }
    UIView *demo=tile(s,box(20,y,w,80),nil,20); edge(demo,rule());
    glyph(demo,@"explore",26,warm(),18,27);
    label(demo,@"先逛逛示例媒体库",14,UIFontWeightMedium,ink(),box(58,18,w-100,21));
    caption(demo,@"离线体验目录和播放页面",12,box(58,43,w-100,18));
    glyph(demo,@"chevron_right",24,muted(),w-42,28);
    hit(demo,demo.bounds,@"先逛逛示例媒体库",^{
        [weak browse:@{@"title":@"示例媒体库",@"demo":@YES,@"url":@"https://demo.invalid/dav/"} focus:nil play:NO];
    });
    y+=100;
    glyph(s,@"lock",12,muted(),width/2-70,y+3);
    caption(s,@"连接配置仅保存在本机",11,box(width/2-52,y,130,18));
    return y+18;
}
- (void)recent {
    self.records=history();
    CGFloat w=self.body.bounds.size.width; __weak Home *weak=self;
    UITableView *tv=[[UITableView alloc] initWithFrame:self.body.bounds style:UITableViewStylePlain];
    tv.backgroundColor=dark(); tv.separatorStyle=UITableViewCellSeparatorStyleNone;
    tv.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
    tv.contentInset=UIEdgeInsetsMake(0,0,96+self.view.safeAreaInsets.bottom,0);
    tv.estimatedRowHeight=162; tv.showsVerticalScrollIndicator=NO;
    UIView *head=tile(nil,box(0,0,w,self.records.count?100:320),dark(),0);
    label(head,@"继续上次的故事",27,UIFontWeightSemibold,ink(),box(20,12,w-94,44));
    caption(head,@"记录每一次观看，随时继续播放。",13,box(20,64,w-40,19));
    if (self.records.count) textButton(head,box(w-76,12,56,44),@"清空",NO,^{
        confirm(weak,@"清空观看记录？",@"将移除本机的观看记录和对应续播进度。",@"清空",^{
            [defaults() setObject:@[] forKey:@"watchHistory"]; weak.historyOffset=CGPointZero; [weak displayPage];
        });
    });
    else empty(head,134,@"history",@"还没有观看记录",@"从媒体库播放视频后，会在这里保存观看进度。");
    tv.tableHeaderView=head; tv.delegate=self; tv.dataSource=self; self.scroll=tv; self.recentList=tv;
    [self.body addSubview:tv]; [tv reloadData]; [tv layoutIfNeeded];
    tv.contentOffset=CGPointMake(0,MAX(0,MIN(self.historyOffset.y,tv.contentSize.height+tv.contentInset.bottom-tv.bounds.size.height)));
}
- (NSInteger)tableView:(UITableView *)tv numberOfRowsInSection:(NSInteger)section { return self.records.count; }
- (CGFloat)tableView:(UITableView *)tv heightForRowAtIndexPath:(NSIndexPath *)ip { return 166; }
- (UITableViewCell *)tableView:(UITableView *)tv cellForRowAtIndexPath:(NSIndexPath *)ip {
    UITableViewCell *cell=[tv dequeueReusableCellWithIdentifier:@"watch"];
    if (!cell) cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"watch"];
    cell.backgroundColor=dark(); cell.selectionStyle=UITableViewCellSelectionStyleNone;
    wipe(cell.contentView); CGFloat w=tv.bounds.size.width-40;
    UIView *v=tile(cell.contentView,box(20,0,w,154),panel(),20);
    NSDictionary *r=self.records[ip.row],*item=server(r[@"key"]); NSURL *url=[NSURL URLWithString:r[@"url"]];
    __weak Home *weak=self;
    label(v,url.lastPathComponent,15,UIFontWeightMedium,ink(),box(18,12,w-76,48)).numberOfLines=2;
    iconButton(v,box(w-58,12,48,48),@"close",18,muted(),@"删除观看记录",^{
        NSMutableArray *list=history().mutableCopy; [list removeObject:r]; [defaults() setObject:list forKey:@"watchHistory"];
        [weak remember]; [weak displayPage];
    });
    caption(v,item[@"title"]?:@"原连接已移除或修改",12,box(18,60,w-36,18));
    BOOL done=[r[@"completed"] boolValue]; double pos=[r[@"seconds"] doubleValue],total=[r[@"total"] doubleValue];
    tile(v,box(18,88,w-36,4),rgb(0x294B3D),2); tile(v,box(18,88,(w-36)*MAX(0,MIN(1,pos/MAX(1,total))),4),mint(),2);
    NSString *progress=done?[@"已看完 · " stringByAppendingString:displayTime(pos)]:[NSString stringWithFormat:@"%@ / %@",displayTime(pos),displayTime(total)];
    UILabel *time=caption(v,progress,12,box(18,100,w-158,18)); time.adjustsFontSizeToFitWidth=YES;
    if (r[@"updated"]) caption(v,[NSDateFormatter localizedStringFromDate:r[@"updated"] dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterShortStyle],10,box(18,122,w-148,15));
    UIColor *t=item?mint():muted();
    iconButton(v,box(w-139,97,44,44),@"folder_open",18,t,@"定位文件夹",^{ [weak browse:item focus:url play:NO]; }).enabled=item!=nil;
    label(v,done?@"重新播放":pos>0?@"继续播放":@"播放",12,0,t,box(w-94,100,56,38)).textAlignment=NSTextAlignmentRight;
    glyph(v,@"play_arrow",20,t,w-38,109);
    return cell;
}
- (void)tableView:(UITableView *)tv didSelectRowAtIndexPath:(NSIndexPath *)ip {
    NSDictionary *r=self.records[ip.row];
    [self browse:server(r[@"key"]) focus:[NSURL URLWithString:r[@"url"]] play:YES];
}
#import "Settings.inc"
@end
