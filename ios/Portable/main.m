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

#import "Watch.h"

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
        self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithImage:[UIImage systemImageNamed:@"internaldrive"] menu:[self cacheMenu]];
        self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemAdd target:self action:@selector(addLibrary)];
    }
}
- (UIMenu *)cacheMenu {
    __weak LibraryView *weak=self;
    NSMutableArray *items=[NSMutableArray array];
    BOOL off=[defaults() boolForKey:@"noCache"];
    [items addObject:[UIAction actionWithTitle:off?@"开启缓存":@"暂停缓存" image:nil identifier:nil handler:^(UIAction *a) {
        [defaults() setBool:!off forKey:@"noCache"]; weak.navigationItem.leftBarButtonItem.menu=[weak cacheMenu];
    }]];
    for (NSString *key in @[@"capacity",@"window"]) {
        BOOL total=[key isEqual:@"capacity"]; NSMutableArray *choices=[NSMutableArray array];
        for (NSNumber *n in (total?@[@1,@2,@5,@10,@20]:@[@1,@2,@5,@0])) {
            NSString *title=n.integerValue?[NSString stringWithFormat:@"%@ GB",n]:@"不限（受总容量限制）";
            UIAction *a=[UIAction actionWithTitle:title image:nil identifier:nil handler:^(UIAction *action) {
                [defaults() setInteger:n.integerValue forKey:key];
                if (total) dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{ [[BlockStore shared] trim]; });
                weak.navigationItem.leftBarButtonItem.menu=[weak cacheMenu];
            }];
            if (n.longLongValue*KPG==(total?kpQuota():kpWindow())) a.state=UIMenuElementStateOn;
            [choices addObject:a];
        }
        [items addObject:[UIMenu menuWithTitle:total?@"缓存容量":@"预缓存大小" children:choices]];
    }
    UIAction *clear=[UIAction actionWithTitle:@"清空播放缓存…" image:nil identifier:nil handler:^(UIAction *a) {
        UIAlertController *alert=[UIAlertController alertControllerWithTitle:@"清空播放缓存？" message:@"保留连接和观看记录。已缓存的媒体和外挂字幕需要重新下载。" preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
        [alert addAction:[UIAlertAction actionWithTitle:@"清空" style:UIAlertActionStyleDestructive handler:^(UIAlertAction *button) {
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
                [[BlockStore shared] clearPrefix:kpRoot()];
                dispatch_async(dispatch_get_main_queue(),^{ notice(weak,@"缓存已清空。"); });
            });
        }]];
        [weak presentViewController:alert animated:YES completion:nil];
    }];
    clear.attributes=UIMenuElementAttributesDestructive; [items addObject:clear];
    return [UIMenu menuWithTitle:@"播放缓存" children:items];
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
    return !self.folder && s==2 ? @"K Player  ·  iOS 预览版 0.2.0\nlibmpv · MKV / MP4 · 外挂字幕\n左上角可调整缓存，左滑可移除连接或记录。":nil;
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
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{ [[BlockStore shared] clearPrefix:[kpRoot() stringByAppendingPathComponent:key]]; });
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
    if (!kpMedia(url)) { notice(self,@"请从播放器的字幕菜单导入字幕，或选择媒体文件。"); return; }
    Watch *watch=[Watch new]; watch.url=url; watch.libraryID=key;
    if (root) {
        Source *source=[Source new]; source.siblings=self.all; source.libraryID=key; source.root=root; source.url=url; source.auth=auth; watch.stream=source;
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
        UIDocumentPickerViewController *picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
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
