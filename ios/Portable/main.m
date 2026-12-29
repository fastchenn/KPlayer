#import "Network.h"

static UIColor *mint(void) { return [UIColor colorWithRed:0.65 green:0.90 blue:0.80 alpha:1]; }
static UIColor *dark(void) { return [UIColor colorWithRed:0.06 green:0.09 blue:0.085 alpha:1]; }
static NSUserDefaults *defaults(void) { return NSUserDefaults.standardUserDefaults; }
static void notice(UIViewController *vc,NSString *msg) {
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"K Player" message:msg preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"知道了" style:UIAlertActionStyleDefault handler:nil]];
    [vc presentViewController:a animated:YES completion:nil];
}

static NSMutableDictionary *vault(NSString *key) {
    return [@{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,
              (__bridge id)kSecAttrService:@"dev.davplayer.ios.portable",
              (__bridge id)kSecAttrAccount:key} mutableCopy];
}
static NSString *readAuth(NSString *key) {
    NSMutableDictionary *q=vault(key);
    q[(__bridge id)kSecReturnData]=@YES;
    CFTypeRef data=NULL;
    if (SecItemCopyMatching((__bridge CFDictionaryRef)q,&data)!=errSecSuccess) return nil;
    return [[NSString alloc] initWithData:CFBridgingRelease(data) encoding:NSUTF8StringEncoding];
}
static BOOL saveAuth(NSString *key,NSString *auth) {
    NSMutableDictionary *q=vault(key);
    q[(__bridge id)kSecValueData]=[auth dataUsingEncoding:NSUTF8StringEncoding];
    q[(__bridge id)kSecAttrAccessible]=(__bridge id)kSecAttrAccessibleWhenUnlockedThisDeviceOnly;
    return SecItemAdd((__bridge CFDictionaryRef)q,NULL)==errSecSuccess;
}

@interface Watch : UIViewController
@property(nonatomic,strong) NSURL *url;
@property(nonatomic,strong) MediaStream *stream;
@property(nonatomic,strong) AVPlayer *player;
@property(nonatomic,strong) id timer;
@property(nonatomic,copy) NSString *libraryID;
@property(nonatomic) BOOL scoped;
@end
@implementation Watch
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title=self.url.lastPathComponent;
    self.view.backgroundColor=UIColor.blackColor;
    self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(close)];
    if (!self.stream) self.scoped=[self.url startAccessingSecurityScopedResource];
    AVPlayerItem *item=self.stream ? [self.stream item]:[AVPlayerItem playerItemWithURL:self.url];
    AVPlayerViewController *vc=[AVPlayerViewController new];
    self.player=[AVPlayer playerWithPlayerItem:item];
    vc.player=self.player; vc.allowsPictureInPicturePlayback=NO;
    [self addChildViewController:vc]; [self.view addSubview:vc.view]; [vc didMoveToParentViewController:self];
    vc.view.translatesAutoresizingMaskIntoConstraints=NO;
    [NSLayoutConstraint activateConstraints:@[
        [vc.view.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [vc.view.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor],
        [vc.view.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor],
        [vc.view.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor]]];
    [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryPlayback error:NULL];
    [AVAudioSession.sharedInstance setActive:YES error:NULL];
    NSDictionary *last=[defaults() dictionaryForKey:@"resume"];
    if (self.libraryID && [last[@"key"] isEqual:self.libraryID] && [last[@"url"] isEqual:self.url.absoluteString])
        [self.player seekToTime:CMTimeMakeWithSeconds([last[@"seconds"] doubleValue],600)];
    __weak typeof(self) weakSelf=self;
    self.timer=[self.player addPeriodicTimeObserverForInterval:CMTimeMake(5,1) queue:dispatch_get_main_queue() usingBlock:^(CMTime t) { [weakSelf record]; }];
    [item addObserver:self forKeyPath:@"status" options:NSKeyValueObservingOptionInitial|NSKeyValueObservingOptionNew context:NULL];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(background:) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [self.player play];
}
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)o change:(NSDictionary *)change context:(void *)ctx {
    if (self.player.currentItem.status==AVPlayerItemStatusFailed) dispatch_async(dispatch_get_main_queue(),^{
        if (self.view.window && !self.presentedViewController) notice(self,@"无法播放。请检查网络、媒体编码，以及 WebDAV 是否支持分段读取。");
    });
}
- (void)background:(NSNotification *)n { [self.player pause]; [self record]; }
- (void)record {
    if (!self.libraryID) return;
    double t=CMTimeGetSeconds(self.player.currentTime), total=CMTimeGetSeconds(self.player.currentItem.duration);
    if (!isfinite(t) || !isfinite(total) || total<=0 || t<2) return;
    if (t>=total-2) [defaults() removeObjectForKey:@"resume"];
    else [defaults() setObject:@{@"url":self.url.absoluteString,@"key":self.libraryID,@"seconds":@(t),@"total":@(total)} forKey:@"resume"];
}
- (void)close {
    [self.player pause]; [self record];
    [self.player.currentItem removeObserver:self forKeyPath:@"status"];
    [self.player removeTimeObserver:self.timer]; self.timer=nil;
    [self.player replaceCurrentItemWithPlayerItem:nil]; [self.stream stop];
    if (self.scoped) [self.url stopAccessingSecurityScopedResource];
    [AVAudioSession.sharedInstance setActive:NO withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:NULL];
    [self dismissViewControllerAnimated:YES completion:nil];
}
@end

@interface LibraryView : UITableViewController <UIDocumentPickerDelegate,UISearchResultsUpdating>
@property(nonatomic,strong) NSURL *root,*folder;
@property(nonatomic,copy) NSString *auth,*key;
@property(nonatomic,strong) NSArray<NSURL *> *all,*shown;
@property(nonatomic,strong) NSArray<NSDictionary *> *libraries;
@property(nonatomic,strong) NSDictionary *recent;
@property(nonatomic) BOOL busy;
@end
@implementation LibraryView
- (instancetype)init { return [super initWithStyle:UITableViewStyleInsetGrouped]; }
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor=dark();
    self.tableView.rowHeight=72;
    self.navigationItem.largeTitleDisplayMode=UINavigationItemLargeTitleDisplayModeAutomatic;
    if (self.folder) {
        self.title=[self.root isEqual:self.folder]?self.root.host:self.folder.lastPathComponent;
        UISearchController *search=[[UISearchController alloc] initWithSearchResultsController:nil];
        search.obscuresBackgroundDuringPresentation=NO;
        search.searchBar.placeholder=@"搜索当前目录"; search.searchResultsUpdater=self;
        self.navigationItem.searchController=search;
        self.definesPresentationContext=YES;
        self.refreshControl=[UIRefreshControl new];
        [self.refreshControl addTarget:self action:@selector(reload) forControlEvents:UIControlEventValueChanged];
        if (!self.all) [self reload];
    } else {
        self.title=@"K Player";
        self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemAdd target:self action:@selector(addLibrary)];
    }
}
- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    if (!self.folder) [self refreshHome];
}
- (void)refreshHome {
    self.libraries=[defaults() arrayForKey:@"servers"] ?: @[];
    self.recent=[defaults() dictionaryForKey:@"resume"];
    [self.tableView reloadData];
}
- (void)reload {
    if (self.busy) return;
    self.busy=YES; self.navigationItem.prompt=@"正在读取目录…";
    [[Directory new] load:self.folder auth:self.auth done:^(NSArray *files,NSString *error) {
        self.busy=NO; self.navigationItem.prompt=nil; [self.refreshControl endRefreshing];
        if (error) { if (self.view.window) notice(self,error); return; }
        self.all=files; [self updateSearchResultsForSearchController:self.navigationItem.searchController];
    }];
}
- (void)updateSearchResultsForSearchController:(UISearchController *)controller {
    NSString *q=controller.searchBar.text;
    self.shown=q.length ? [self.all filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSURL *u,NSDictionary *bindings) {
        return [u.lastPathComponent localizedCaseInsensitiveContainsString:q];
    }]]:self.all;
    [self.tableView reloadData];
}
- (NSInteger)numberOfSectionsInTableView:(UITableView *)tv { return self.folder ? 1:3; }
- (NSInteger)tableView:(UITableView *)tv numberOfRowsInSection:(NSInteger)s {
    return self.folder ? self.shown.count : s==0 ? 2 : s==1 ? (self.recent ? 1:0):self.libraries.count;
}
- (NSString *)tableView:(UITableView *)tv titleForHeaderInSection:(NSInteger)s {
    if (self.folder) return self.shown.count ? [NSString stringWithFormat:@"%lu 项",(unsigned long)self.shown.count] : self.busy ? nil:@"没有文件";
    return s==0?@"媒体库":s==1?(self.recent ? @"继续观看":nil):@"我的连接";
}
- (NSString *)tableView:(UITableView *)tv titleForFooterInSection:(NSInteger)s {
    return !self.folder && s==2 ? @"K Player  ·  iOS 预览版 0.1.0\n支持系统可解码的 MP4、M4V、MOV 和常见音频。左滑可移除连接或记录。":nil;
}
- (UITableViewCell *)tableView:(UITableView *)tv cellForRowAtIndexPath:(NSIndexPath *)ip {
    UITableViewCell *cell=[tv dequeueReusableCellWithIdentifier:@"item"];
    if (!cell) cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"item"];
    NSString *name,*icon,*detail=nil;
    if (self.folder) {
        NSURL *u=self.shown[ip.row]; name=u.lastPathComponent;
        icon=u.hasDirectoryPath?@"folder.fill":@"play.rectangle.fill";
        detail=u.hasDirectoryPath?@"文件夹":u.pathExtension.uppercaseString;
    } else if (ip.section==0) {
        name=ip.row ? @"本地文件":@"添加 WebDAV";
        icon=ip.row ? @"folder.fill":@"plus.circle.fill";
        detail=ip.row ? @"从「文件」选择视频或音频":@"连接家庭服务器或网盘";
    } else if (ip.section==1) {
        name=[NSURL URLWithString:self.recent[@"url"]].lastPathComponent; icon=@"play.fill";
        detail=[NSString stringWithFormat:@"已看 %.0f%%",100*[self.recent[@"seconds"] doubleValue]/[self.recent[@"total"] doubleValue]];
    } else {
        NSDictionary *d=self.libraries[ip.row]; name=d[@"title"]; detail=[NSURL URLWithString:d[@"url"]].host;
        icon=@"externaldrive.connected.to.line.below.fill";
    }
    UIListContentConfiguration *c=cell.defaultContentConfiguration;
    c.text=name; c.secondaryText=detail; c.textProperties.numberOfLines=2;
    c.image=[UIImage systemImageNamed:icon]; c.imageProperties.tintColor=mint();
    c.secondaryTextProperties.color=UIColor.secondaryLabelColor;
    cell.contentConfiguration=c;
    cell.backgroundColor=[UIColor colorWithRed:0.11 green:0.15 blue:0.14 alpha:1];
    cell.accessoryType=UITableViewCellAccessoryDisclosureIndicator;
    return cell;
}
- (BOOL)tableView:(UITableView *)tv canEditRowAtIndexPath:(NSIndexPath *)ip { return !self.folder && ip.section>0; }
- (void)tableView:(UITableView *)tv commitEditingStyle:(UITableViewCellEditingStyle)style forRowAtIndexPath:(NSIndexPath *)ip {
    if (style!=UITableViewCellEditingStyleDelete) return;
    if (ip.section==2) {
        NSMutableArray *a=self.libraries.mutableCopy; NSString *key=a[ip.row][@"key"];
        SecItemDelete((__bridge CFDictionaryRef)vault(key));
        if ([self.recent[@"key"] isEqual:key]) [defaults() removeObjectForKey:@"resume"];
        [a removeObjectAtIndex:ip.row]; [defaults() setObject:a forKey:@"servers"];
    } else [defaults() removeObjectForKey:@"resume"];
    [self refreshHome];
}
- (void)open:(NSURL *)url root:(NSURL *)root key:(NSString *)key auth:(NSString *)auth files:(NSArray *)files {
    if (root && !inside(url,root)) { notice(self,@"路径超出连接目录。"); return; }
    if (url.hasDirectoryPath) {
        LibraryView *next=[LibraryView new];
        next.root=root; next.folder=url; next.key=key; next.auth=auth; next.all=files; next.shown=files;
        [self.navigationController pushViewController:next animated:YES]; return;
    }
    if (![@[@"mp4",@"mov",@"m4v",@"mp3",@"m4a",@"aac",@"aif",@"aiff",@"wav",@"flac",@"caf"] containsObject:url.pathExtension.lowercaseString]) {
        notice(self,@"此预览版暂不支持该格式，请使用 MP4、M4V、MOV 或常见音频。"); return;
    }
    Watch *watch=[Watch new]; watch.url=url; watch.libraryID=key;
    if (root) {
        MediaStream *source=[MediaStream new]; source.root=root; source.url=url; source.auth=auth; watch.stream=source;
    }
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:watch];
    nav.modalPresentationStyle=UIModalPresentationFullScreen;
    [self presentViewController:nav animated:YES completion:nil];
}
- (void)tableView:(UITableView *)tv didSelectRowAtIndexPath:(NSIndexPath *)ip {
    [tv deselectRowAtIndexPath:ip animated:YES];
    if (self.busy && !self.folder) return;
    if (self.folder) { [self open:self.shown[ip.row] root:self.root key:self.key auth:self.auth files:nil]; return; }
    if (ip.section==0) {
        if (ip.row==0) { [self addLibrary]; return; }
        UIDocumentPickerViewController *picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeMovie,UTTypeAudio] asCopy:NO];
        picker.delegate=self; [self presentViewController:picker animated:YES completion:nil]; return;
    }
    NSDictionary *d=nil;
    if (ip.section==1) {
        for (NSDictionary *entry in self.libraries) if ([entry[@"key"] isEqual:self.recent[@"key"]]) d=entry;
    } else d=self.libraries[ip.row];
    if (!d) return;
    NSURL *root=[NSURL URLWithString:d[@"url"]];
    NSString *auth=[d[@"basic"] boolValue] ? readAuth(d[@"key"]):nil;
    if ([d[@"basic"] boolValue] && !auth) { notice(self,@"钥匙串不可用，请重新添加或选择仅本次连接。"); return; }
    [self open:ip.section==1 ? [NSURL URLWithString:self.recent[@"url"]]:root root:root key:d[@"key"] auth:auth files:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController *)picker didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    if (!urls.count) return;
    dispatch_async(dispatch_get_main_queue(),^{ [self open:urls.firstObject root:nil key:nil auth:nil files:nil]; });
}
- (void)addLibrary {
    if (self.busy) return;
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"添加 WebDAV" message:@"建议使用 HTTPS。HTTP 会明文发送账号和密码。保存连接会将凭据存入设备钥匙串。" preferredStyle:UIAlertControllerStyleAlert];
    for (NSString *label in @[@"名称（选填）",@"https://nas.example.com/dav/",@"用户名（匿名请留空）",@"密码"]) {
        [a addTextFieldWithConfigurationHandler:^(UITextField *t) {
            t.placeholder=label; t.autocapitalizationType=UITextAutocapitalizationTypeNone;
            t.autocorrectionType=UITextAutocorrectionTypeNo;
            t.secureTextEntry=[label isEqual:@"密码"];
            if ([label hasPrefix:@"https"]) t.keyboardType=UIKeyboardTypeURL;
        }];
    }
    __weak UIAlertController *weakAlert=a;
    for (NSString *title in @[@"验证并保存",@"仅本次连接"]) {
        [a addAction:[UIAlertAction actionWithTitle:title style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            NSArray<UITextField *> *f=weakAlert.textFields;
            NSString *name=f[0].text,*address=[f[1].text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            NSString *user=f[2].text,*pass=f[3].text;
            BOOL save=[title isEqual:@"验证并保存"];
            dispatch_async(dispatch_get_main_queue(),^{ [self connect:address title:name user:user pass:pass save:save]; });
        }]];
    }
    [a addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}
- (void)connect:(NSString *)address title:(NSString *)title user:(NSString *)user pass:(NSString *)pass save:(BOOL)save {
    if (![address hasSuffix:@"/"]) address=[address stringByAppendingString:@"/"];
    NSURL *url=[NSURL URLWithString:address];
    if (!valid(url) || [user containsString:@":"]) { notice(self,@"请填写有效的 HTTP 或 HTTPS 目录地址，账号和密码请分开填写。"); return; }
    NSString *auth=nil;
    if (user.length) {
        NSData *token=[[NSString stringWithFormat:@"%@:%@",user,pass] dataUsingEncoding:NSUTF8StringEncoding];
        auth=[@"Basic " stringByAppendingString:[token base64EncodedStringWithOptions:0]];
    }
    self.busy=YES; self.navigationItem.prompt=@"正在验证连接…";
    [[Directory new] load:url auth:auth done:^(NSArray *files,NSString *error) {
        self.busy=NO; self.navigationItem.prompt=nil;
        if (error) { notice(self,error); return; }
        NSString *key=nil;
        if (save) {
            key=NSUUID.UUID.UUIDString;
            if (auth && !saveAuth(key,auth)) { notice(self,@"钥匙串写入失败，请检查签名，或选择仅本次连接。"); return; }
            NSMutableArray *a=self.libraries.mutableCopy;
            [a insertObject:@{@"key":key,@"url":url.absoluteString,@"title":title.length?title:url.host,@"basic":@(auth!=nil)} atIndex:0];
            [defaults() setObject:a forKey:@"servers"]; [self refreshHome];
        }
        [self open:url root:url key:key auth:auth files:files];
    }];
}
@end

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation AppDelegate
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    UIWindow *w=[[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:[LibraryView new]];
    nav.navigationBar.prefersLargeTitles=YES;
    w.tintColor=mint(); w.backgroundColor=dark(); w.overrideUserInterfaceStyle=UIUserInterfaceStyleDark;
    w.rootViewController=nav; self.window=w; [w makeKeyAndVisible]; return YES;
}
@end
int main(int argc,char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass(AppDelegate.class)); }
}
