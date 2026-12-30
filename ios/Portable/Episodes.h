@interface Episodes : UIViewController <UITableViewDataSource,UITableViewDelegate>
@property(nonatomic,strong) NSArray<NSURL *> *choices;
@property(nonatomic,strong) NSURL *current;
@property(nonatomic,copy) void (^choose)(NSURL *);
@property(nonatomic,strong) UITableView *table;
@property(nonatomic,strong) UIView *panelView;
@property(nonatomic,strong) UILabel *message;
@property(nonatomic,strong) UIButton *dismissButton,*retry;
@property(nonatomic,copy) KPAction refresh;
@property(nonatomic) BOOL failed;
@end
@implementation Episodes
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor=[UIColor colorWithWhite:0 alpha:.55];
    __weak Episodes *weak=self;
    UIButton *back=hit(self.view,self.view.bounds,@"关闭选集",^{[weak dismissViewControllerAnimated:YES completion:nil];});
    back.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    self.panelView=tile(self.view,CGRectZero,panel(),24); self.panelView.clipsToBounds=YES;
    label(self.panelView,@"选集",16,UIFontWeightMedium,ink(),box(20,4,120,48));
    self.dismissButton=iconButton(self.panelView,CGRectZero,@"close",24,ink(),@"关闭选集",^{[weak dismissViewControllerAnimated:YES completion:nil];});
    self.table=[[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain]; self.table.delegate=self; self.table.dataSource=self;
    self.table.backgroundColor=panel(); self.table.separatorStyle=UITableViewCellSeparatorStyleNone;
    self.table.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
    [self.panelView addSubview:self.table];
    self.message=label(self.panelView,@"正在读取选集…",14,0,ink(),CGRectZero);
    self.retry=textButton(self.panelView,CGRectZero,@"重试",NO,^{ if (weak.refresh) { weak.failed=NO; [weak.view setNeedsLayout]; weak.refresh(); } });
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=self.view.safeAreaLayoutGuide.layoutFrame;
    CGFloat w=MIN(420,safe.size.width-32),h=MIN(safe.size.height-24,60+MAX(1,self.choices.count)*56+(self.failed?40:0));
    self.panelView.frame=box(CGRectGetMidX(safe)-w/2,CGRectGetMidY(safe)-h/2,w,h);
    self.dismissButton.frame=box(w-56,4,48,48);
    self.table.frame=box(0,52,w,h-60);
    self.message.frame=box(20,52,w-40,48); self.message.numberOfLines=2;
    self.message.text=self.failed?@"无法读取选集，请检查服务器连接。":self.choices?@"此文件夹没有可选视频。":@"正在读取选集…";
    self.message.hidden=self.choices.count>0; self.retry.hidden=!self.failed;
    self.retry.frame=box(12,100,64,40);
}
- (void)populate:(NSArray *)files {
    NSMutableArray *items=[NSMutableArray array];
    for (NSURL *u in files) if (kpMedia(u)) [items addObject:u];
    self.choices=items; [self.table reloadData]; [self.view setNeedsLayout];
    dispatch_async(dispatch_get_main_queue(),^{
        NSUInteger n=[self.choices indexOfObject:self.current];
        if (n!=NSNotFound) [self.table scrollToRowAtIndexPath:[NSIndexPath indexPathForRow:n inSection:0] atScrollPosition:UITableViewScrollPositionMiddle animated:NO];
    });
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)section { return self.choices.count; }
- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)i { return 56; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i {
    UITableViewCell *c=[t dequeueReusableCellWithIdentifier:@"episode"];
    if (!c) c=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"episode"];
    c.backgroundColor=panel(); wipe(c.contentView);
    NSURL *url=self.choices[i.row]; BOOL selected=[url.path isEqual:self.current.path];
    CGFloat w=t.bounds.size.width;
    label(c.contentView,url.lastPathComponent,14,0,selected?mint():ink(),box(20,4,w-74,48)).numberOfLines=2;
    if (selected) glyph(c.contentView,@"check",22,mint(),w-42,17);
    return c;
}
- (void)tableView:(UITableView *)tv didSelectRowAtIndexPath:(NSIndexPath *)ip {
    NSURL *url=self.choices[ip.row]; void (^choice)(NSURL *)=self.choose;
    [self dismissViewControllerAnimated:YES completion:^{ if (choice) choice(url); }];
}
@end

@interface PlayerNavigation : UINavigationController
@end
@implementation PlayerNavigation
- (UIViewController *)childViewControllerForStatusBarHidden { return self.topViewController; }
- (UIViewController *)childViewControllerForHomeIndicatorAutoHidden { return self.topViewController; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return self.topViewController.supportedInterfaceOrientations; }
@end
