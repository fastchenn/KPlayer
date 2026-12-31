// Same hierarchy as DemoLibrary.kt. Nothing under this sentinel is fetched.
static NSArray *demoEntries(NSURL *root,NSURL *folder,NSMutableDictionary *sizes) {
    NSMutableArray *urls=[NSMutableArray array];
    void (^append)(NSString *,long long)=^(NSString *name,long long n) {
        NSURL *url=[folder URLByAppendingPathComponent:name isDirectory:n<0];
        [urls addObject:url]; if (n>=0) sizes[url]=@(n);
    };
    if ([root isEqual:folder]) {
        append(@"电影",-1); append(@"剧集",-1); append(@"纪录片",-1);
        append(@"沿着海岸线 · 示例影片.mkv",2864234496LL);
    } else if ([folder.lastPathComponent isEqual:@"电影"]) {
        append(@"沿着海岸线.mkv",2864234496LL); append(@"夏日来信.mp4",1438654464); append(@"沿着海岸线.srt",48920);
    } else if ([folder.lastPathComponent isEqual:@"剧集"]) {
        for (int i=1;i<=5;i++) append([NSString stringWithFormat:@"山间慢行 · 第 %02d 集.mkv",i],782094336);
    } else append(@"森林里的四季.mp4",4302000000LL);
    return urls;
}
static void presentMedia(UIViewController *from,NSURL *url,NSURL *root,NSString *name,NSString *auth,NSString *key,
                         NSArray *files,NSDictionary *sizes,NSDictionary *versions,BOOL demo,BOOL explicitResume) {
    if (root && !inside(url,root)) { notice(from,@"路径超出连接目录。"); return; }
    if (!kpMedia(url)) { notice(from,@"请选择媒体文件。可在播放器的字幕菜单导入字幕。"); return; }
    Watch *watch=[Watch new]; watch.url=url; watch.libraryID=key; watch.serverName=name;
    watch.sizes=sizes; watch.versions=versions; watch.demo=demo; watch.explicitResume=explicitResume; watch.demoFiles=demo?files:nil;
    if (root && !demo) {
        Source *s=[Source new]; s.url=url; s.root=root; s.auth=auth; s.libraryID=key; s.siblings=files; s.listedSize=[sizes[url] longLongValue]; s.versionHint=versions[url]; watch.stream=s;
    }
    UINavigationController *nav=[[PlayerNavigation alloc] initWithRootViewController:watch];
    [nav setNavigationBarHidden:YES animated:NO];
    nav.modalPresentationStyle=UIModalPresentationFullScreen;
    [from presentViewController:nav animated:YES completion:nil];
}
static NSArray *ordered(NSArray *files,BOOL descending) {
    NSMutableDictionary *keys=[NSMutableDictionary dictionary];
    for (NSURL *u in files) {
        NSString *n=u.lastPathComponent.precomposedStringWithCompatibilityMapping;
        NSString *roman=[n stringByApplyingTransform:NSStringTransformMandarinToLatin reverse:NO]?:n;
        keys[u]=[[roman stringByFoldingWithOptions:NSDiacriticInsensitiveSearch|NSCaseInsensitiveSearch locale:nil] stringByReplacingOccurrencesOfString:@" " withString:@""];
    }
    return [files sortedArrayUsingComparator:^NSComparisonResult(NSURL *a, NSURL *b){
        if (a.hasDirectoryPath!=b.hasDirectoryPath) return a.hasDirectoryPath?NSOrderedAscending:NSOrderedDescending;
        NSComparisonResult r=[keys[a] compare:keys[b] options:NSNumericSearch|NSCaseInsensitiveSearch];
        if (r==NSOrderedSame) r=[a.lastPathComponent compare:b.lastPathComponent];
        return descending?-r:r;
    }];
}
@interface Browser : UIViewController <UITableViewDelegate,UITableViewDataSource,UITextViewDelegate,UITextFieldDelegate>
@property(nonatomic,strong) NSURL *root,*folder,*focus;
@property(nonatomic,copy) NSString *libraryName,*auth,*key,*failure;
@property(nonatomic,strong) UITableView *list;
@property(nonatomic,strong) UIView *header;
@property(nonatomic,strong) UITextField *search;
@property(nonatomic,strong) UILabel *count;
@property(nonatomic,strong) NSArray<NSURL *> *files,*shown,*crumbs;
@property(nonatomic,strong) NSDictionary *sizes,*versions;
@property(nonatomic) BOOL demo,loading,searching,descending;
@property(nonatomic) NSInteger filter;
@property(nonatomic) CGSize lastSize;
@property(nonatomic) CGFloat keyboard;
@end

@implementation Browser
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor=dark();
    self.header=tile(self.view,CGRectZero,dark(),0);
    self.list=[[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain];
    self.list.dataSource=self; self.list.delegate=self; self.list.backgroundColor=dark();
    self.list.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
    self.list.separatorStyle=UITableViewCellSeparatorStyleNone; self.list.clipsToBounds=YES;
    self.list.contentInset=UIEdgeInsetsMake(8,0,8,0); self.list.estimatedRowHeight=78;
    self.list.keyboardDismissMode=UIScrollViewKeyboardDismissModeOnDrag; [self.view addSubview:self.list];
    self.search=[UITextField new]; self.search.font=font(16,0); self.search.textColor=ink();
    self.search.returnKeyType=UIReturnKeySearch; self.search.delegate=self; self.search.autocorrectionType=UITextAutocorrectionTypeNo;
    self.search.attributedPlaceholder=[[NSAttributedString alloc] initWithString:@"搜索当前目录" attributes:@{NSForegroundColorAttributeName:muted()}];
    self.search.leftView=tile(nil,box(0,0,48,56),nil,0); glyph(self.search.leftView,@"search",24,muted(),12,16);
    self.search.leftViewMode=UITextFieldViewModeAlways; self.search.clearButtonMode=UITextFieldViewModeWhileEditing;
    self.search.layer.cornerRadius=4; edge(self.search,kpOutline());
    [self.search addTarget:self action:@selector(updateFilter) forControlEvents:UIControlEventEditingChanged];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(keyboardFrame:) name:UIKeyboardWillChangeFrameNotification object:nil];
    [self reload];
}
- (void)keyboardFrame:(NSNotification *)n {
    if (!self.view.window) return;
    CGRect frame=[n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
    CGFloat overlap=MAX(0,CGRectGetMaxY(self.list.frame)-[self.view convertRect:frame fromView:nil].origin.y);
    self.list.contentInset=UIEdgeInsetsMake(8,0,8+overlap,0);
}
- (BOOL)textFieldShouldReturn:(UITextField *)field { [field resignFirstResponder]; return YES; }
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=self.view.safeAreaLayoutGuide.layoutFrame;
    if (CGSizeEqualToSize(self.lastSize,safe.size) && CGPointEqualToPoint(self.header.frame.origin,safe.origin)) return;
    self.lastSize=safe.size;
    [self buildHeader];
    [self.list reloadData]; [self showState];
}
- (void)go:(NSURL *)url {
    if (!inside(url,self.root)) return;
    for (UIViewController *vc in self.navigationController.viewControllers) {
        if ([vc isKindOfClass:Browser.class] && [((Browser *)vc).folder.path isEqual:url.path]) {
            [self.navigationController popToViewController:vc animated:YES]; return;
        }
    }
    Browser *b=[Browser new]; b.folder=url; b.root=self.root; b.key=self.key;
    b.auth=self.auth; b.libraryName=self.libraryName; b.demo=self.demo;
    [self.navigationController pushViewController:b animated:YES];
}
- (void)back {
    if (self.navigationController.viewControllers.count==2 && ![self.root.path isEqual:self.folder.path]) {
        self.folder=self.folder.URLByDeletingLastPathComponent; self.focus=nil; self.searching=NO;
        self.search.text=@""; self.filter=0; self.descending=NO; [self buildHeader]; [self reload];
    } else [self.navigationController popViewControllerAnimated:YES];
}
- (void)breadcrumb:(CGFloat)w y:(CGFloat)y {
    NSMutableArray *path=[NSMutableArray array]; NSURL *u=self.folder;
    while (inside(u,self.root) && path.count<512) {
        [path insertObject:u atIndex:0]; if ([u.path isEqual:self.root.path]) break;
        NSURL *parent=u.URLByDeletingLastPathComponent; if ([parent.path isEqual:u.path]) break; u=parent;
    }
    self.crumbs=path;
    UITextView *text=[[UITextView alloc] initWithFrame:box(24,y,w-48,66)];
    text.editable=NO; text.delegate=self; text.backgroundColor=UIColor.clearColor;
    text.textContainerInset=UIEdgeInsetsZero; text.textContainer.lineFragmentPadding=0;
    text.linkTextAttributes=@{NSForegroundColorAttributeName:mint(),NSUnderlineStyleAttributeName:@0};
    NSMutableAttributedString *a=[NSMutableAttributedString new];
    NSTextAttachment *home=[NSTextAttachment new];
    home.image=[md(@"home",16) imageWithTintColor:mint() renderingMode:UIImageRenderingModeAlwaysOriginal];
    home.bounds=box(0,-3,16,16); [a appendAttributedString:[NSAttributedString attributedStringWithAttachment:home]];
    [a appendAttributedString:[[NSAttributedString alloc] initWithString:@" 主页"]];
    [a addAttribute:NSLinkAttributeName value:[NSURL URLWithString:@"kpnav://home"] range:NSMakeRange(0,a.length)];
    for (NSUInteger i=0;i<path.count;i++) {
        [a appendAttributedString:[[NSAttributedString alloc] initWithString:i?@"  /  ":@"  -  "]];
        NSString *name=i?self.crumbs[i].lastPathComponent:@"根目录";
        [a appendAttributedString:[[NSAttributedString alloc] initWithString:name attributes:@{NSLinkAttributeName:[NSURL URLWithString:[NSString stringWithFormat:@"kpnav://open/%lu",(unsigned long)i]]}]];
    }
    NSMutableParagraphStyle *p=[NSMutableParagraphStyle new]; p.minimumLineHeight=22; p.maximumLineHeight=22;
    [a addAttributes:@{NSFontAttributeName:font(13,0),NSParagraphStyleAttributeName:p,NSForegroundColorAttributeName:muted()} range:NSMakeRange(0,a.length)];
    text.attributedText=a; [self.header addSubview:text];
}
- (BOOL)textView:(UITextView *)v shouldInteractWithURL:(NSURL *)url inRange:(NSRange)range interaction:(UITextItemInteraction)interaction {
    if (![url.scheme isEqual:@"kpnav"]) return NO;
    if ([url.host isEqual:@"home"]) {
        UIViewController *home=self.navigationController.viewControllers.firstObject;
        [NSNotificationCenter.defaultCenter postNotificationName:@"KPReturnHome" object:home];
        [self.navigationController popToRootViewControllerAnimated:YES];
    } else if (url.lastPathComponent.integerValue<self.crumbs.count) [self go:self.crumbs[url.lastPathComponent.integerValue]];
    return NO;
}
- (void)buildHeader {
    CGRect safe=self.view.safeAreaLayoutGuide.layoutFrame; CGFloat w=safe.size.width;
    if (w<1) return;
    BOOL first=self.search.isFirstResponder, compact=safe.size.height<470;
    if (!self.searching) [self.search resignFirstResponder];
    for (UIView *child in self.header.subviews) if (child!=self.search || !self.searching) [child removeFromSuperview];
    __weak Browser *weak=self;
    UIView *header=self.header;
    BOOL root=[self.folder.path isEqual:self.root.path];
    iconButton(header,box(4,8,48,48),@"arrow_back",24,ink(),@"返回上一级",^{ [weak back]; });
    label(header,root?self.libraryName:self.folder.lastPathComponent,19,UIFontWeightSemibold,ink(),box(64,10,w-168,26));
    caption(header,root?@"WebDAV 媒体库":self.libraryName,11,box(64,36,w-168,17));
    iconButton(header,box(w-100,8,48,48),@"search",24,muted(),@"搜索当前目录",^{
        weak.searching=!weak.searching; if (!weak.searching) weak.search.text=@"";
        [weak buildHeader]; [weak updateFilter]; if (weak.searching) [weak.search becomeFirstResponder];
    });
    iconButton(header,box(w-52,8,48,48),@"refresh",24,muted(),@"刷新目录",^{ [weak reload]; });
    [self breadcrumb:w y:66]; CGFloat y=compact?94:136;
    if (compact) for (UIView *v in header.subviews) if ([v isKindOfClass:UITextView.class]) v.frame=box(24,66,w-48,24);
    if (self.demo) {
        UIView *note=tile(header,box(20,y,w-40,compact?30:42),[warm() colorWithAlphaComponent:.07],12);
        label(note,@"离线示例 · 文件仅用于界面预览",12,0,warm(),box(12,0,w-64,note.bounds.size.height));
        y+=note.bounds.size.height;
    }
    if (self.searching) {
        self.search.frame=box(20,y+8,w-40,compact?42:56); if (!self.search.superview) [header addSubview:self.search];
        if (first) [self.search becomeFirstResponder]; y+=compact?58:72;
    }
    CGFloat x=20;
    for (int i=0;i<3;i++) {
        BOOL active=i==self.filter; CGFloat width=i==2?68:56;
        UIButton *b=textButton(header,box(x,y+16,width,32),@[@"全部",@"视频",@"文件夹"][i],NO,^{
            weak.filter=i; [weak buildHeader]; [weak updateFilter];
        });
        b.layer.cornerRadius=8; b.titleLabel.font=font(12,UIFontWeightMedium);
        if (active) { b.backgroundColor=rgb(0x4A4458); b.accessibilityTraits|=UIAccessibilityTraitSelected; }
        else edge(b,kpOutline());
        [b setTitleColor:active?rgb(0xE8DEF8):ink() forState:UIControlStateNormal];
        x+=width+8;
    }
    UIButton *sort=iconButton(header,box(w-68,y+8,48,48),@"sort_by_alpha",19,muted(),self.descending?@"改为名称升序":@"改为名称降序",^{
        weak.descending=!weak.descending; weak.files=ordered(weak.files,weak.descending); [weak buildHeader]; [weak updateFilter];
    });
    if (self.descending) sort.tintColor=mint();
    y+=64; self.count=caption(header,@"",11,box(22,y,w-44,16)); y+=26;
    tile(header,box(20,y,w-40,1),rule(),0); y++;
    header.frame=box(safe.origin.x,safe.origin.y,w,y);
    self.list.frame=box(safe.origin.x,safe.origin.y+y,w,safe.size.height-y);
    [self showState];
}
- (void)reload {
    if (self.loading) return;
    self.loading=YES; self.failure=nil; self.shown=@[]; [self.list reloadData]; [self showState];
    NSURL *folder=self.folder;
    if (self.demo) {
        NSMutableDictionary *sizes=[NSMutableDictionary dictionary];
        self.files=ordered(demoEntries(self.root,folder,sizes),self.descending); self.sizes=sizes; self.loading=NO; [self updateFilter]; return;
    }
    Directory *dir=[Directory new];
    __weak Directory *request=dir; __weak Browser *weak=self;
    [dir load:folder auth:self.auth done:^(NSArray *files,NSString *error) {
        Browser *b=weak; if (!b) return;
        b.loading=NO; if (![folder isEqual:b.folder]) { [b reload]; return; }
        b.failure=error; b.sizes=request.sizes; b.versions=request.versions; b.files=ordered(files?:@[],b.descending);
        [b updateFilter];
        if (b.focus) {
            NSUInteger idx=[b.shown indexOfObject:b.focus];
            if (idx!=NSNotFound) [b.list scrollToRowAtIndexPath:[NSIndexPath indexPathForRow:idx inSection:0] atScrollPosition:UITableViewScrollPositionMiddle animated:NO];
        }
    }];
}
- (void)updateFilter {
    if (!self.loading) {
        NSMutableArray *out=[NSMutableArray array];
        for (NSURL *u in self.files) {
            if ((self.filter==1 && !kpMedia(u)) || (self.filter==2 && !u.hasDirectoryPath)) continue;
            if (!self.search.text.length || [u.lastPathComponent localizedCaseInsensitiveContainsString:self.search.text]) [out addObject:u];
        }
        self.shown=out;
    }
    [self.list reloadData]; self.list.contentOffset=CGPointMake(0,-8); [self showState];
}
- (void)showState {
    self.count.text=self.loading?@"正在读取目录…":[NSString stringWithFormat:@"%lu 个项目",(unsigned long)self.shown.count];
    self.list.backgroundView=nil;
    if (self.shown.count && !self.failure) return;
    UIView *bg=[[UIView alloc] initWithFrame:self.list.bounds]; CGFloat w=bg.bounds.size.width;
    if (self.loading) {
        UIActivityIndicatorView *v=[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];
        v.color=mint(); v.center=CGPointMake(w/2,bg.bounds.size.height/2); [bg addSubview:v]; [v startAnimating];
    } else if (self.failure) {
        __weak Browser *weak=self;
        empty(bg,32,@"cloud_off",@"暂时无法打开目录",self.failure);
        textButton(bg,box(w/2-44,MAX(206,168+lines(self.failure,14,w-56)),88,40),@"重试",YES,^{ [weak reload]; });
    } else empty(bg,40,@"folder_open",self.search.text.length?@"没有找到匹配的文件":@"这里还没有文件",self.filter?@"试试切换到「全部」。":@"可以返回上一级，或刷新目录。");
    self.list.backgroundView=bg;
}
- (NSInteger)tableView:(UITableView *)tv numberOfRowsInSection:(NSInteger)s { return self.shown.count; }
- (CGFloat)tableView:(UITableView *)tv heightForRowAtIndexPath:(NSIndexPath *)ip {
    return lines(self.shown[ip.row].lastPathComponent,14,tv.bounds.size.width-156)>23?91:76;
}
- (UITableViewCell *)tableView:(UITableView *)tv cellForRowAtIndexPath:(NSIndexPath *)ip {
    UITableViewCell *cell=[tv dequeueReusableCellWithIdentifier:@"file"];
    if (!cell) cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"file"];
    UIView *v=cell.contentView; wipe(v);
    NSURL *url=self.shown[ip.row]; BOOL folder=url.hasDirectoryPath,media=kpMedia(url);
    CGFloat w=tv.bounds.size.width,h=[self tableView:tv heightForRowAtIndexPath:ip];
    cell.backgroundColor=[self.focus.path isEqual:url.path]?[mint() colorWithAlphaComponent:.07]:dark();
    cell.selectedBackgroundView=tile(nil,CGRectZero,panel(),0);
    cell.selectionStyle=media||folder?UITableViewCellSelectionStyleDefault:UITableViewCellSelectionStyleNone;
    UIColor *c=folder?mint():media?rgb(0xBFC4F5):muted();
    UIView *icon=tile(v,box(22,(h-48)/2,48,48),[c colorWithAlphaComponent:.09],14);
    glyph(icon,folder?@"folder":media?@"play_circle_outline":@"description",26,c,11,11);
    CGFloat top=h==76?17:14;
    UILabel *name=label(v,url.lastPathComponent,14,UIFontWeightMedium,ink(),box(84,top,w-156,h==76?21:42));
    name.numberOfLines=2;
    caption(v,folder?@"文件夹":sizeLabel(self.sizes[url]),11,box(84,CGRectGetMaxY(name.frame)+4,w-156,16));
    if (folder) glyph(v,@"chevron_right",18,muted(),w-40,(h-18)/2);
    else caption(v,url.pathExtension.uppercaseString,10,box(w-68,0,46,h)).textAlignment=NSTextAlignmentRight;
    return cell;
}
- (void)tableView:(UITableView *)tv didSelectRowAtIndexPath:(NSIndexPath *)ip {
    [tv deselectRowAtIndexPath:ip animated:YES]; [self.view endEditing:YES]; NSURL *url=self.shown[ip.row];
    if (url.hasDirectoryPath) [self go:url];
    else if (kpMedia(url)) presentMedia(self,url,self.root,self.libraryName,self.auth,self.key,self.files,self.sizes,self.versions,self.demo,NO);
}
@end
