static NSArray *loginParts(NSString *auth) {
    if (![auth hasPrefix:@"Basic "]) return @[@"",@""];
    NSData *data=[[NSData alloc] initWithBase64EncodedString:[auth substringFromIndex:6] options:0];
    NSString *value=[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    NSRange sep=[value rangeOfString:@":"];
    if (!value || sep.location==NSNotFound) return @[@"",@""];
    return @[[value substringToIndex:sep.location],[value substringFromIndex:sep.location+1]];
}

static void eraseConnection(NSString *key) {
    if (!key.length) return;
    SecItemDelete((__bridge CFDictionaryRef)vault(key));
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        [[BlockStore shared] clearPrefix:[kpRoot() stringByAppendingPathComponent:key]];
    });
}

@interface Editor : UIViewController
@property(nonatomic,strong) NSDictionary *initial;
@property(nonatomic,strong) UIScrollView *scroll;
@property(nonatomic,strong) NSArray<KField *> *fields;
@property(nonatomic,strong) UILabel *error;
@property(nonatomic,strong) UIButton *save;
@property(nonatomic,strong) UIView *bar;
@property(nonatomic) BOOL copyMode;
@property(nonatomic) CGFloat keyboard,prevWidth;
@end

@implementation Editor
- (void)viewDidLoad {
    [super viewDidLoad]; self.view.backgroundColor=dark();
    self.bar=tile(self.view,CGRectZero,dark(),0);
    self.scroll=[UIScrollView new]; self.scroll.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
    self.scroll.keyboardDismissMode=UIScrollViewKeyboardDismissModeOnDrag; [self.view addSubview:self.scroll];
    NSArray *parts=self.initial?loginParts(readAuth(self.initial[@"key"])):@[@"",@""];
    NSArray *start=self.copyMode?homeCopy():@[self.initial[@"title"]?:@"",self.initial[@"url"]?:@"",parts[0],parts[1]];
    NSArray *names=self.copyMode?@[@"标题第一行",@"标题第二行",@"说明文字"]:@[@"连接名称",@"服务器地址",@"用户名",@"密码"];
    NSArray *hints=self.copyMode?defaultCopy():@[@"例如：家里的 NAS",@"https://nas.example.com/dav/",@"",@""];
    NSMutableArray<KField *> *fields=[NSMutableArray array];
    for (int i=0;i<names.count;i++) {
        KField *f=[[KField alloc] initWithLabel:names[i] hint:hints[i] secure:i==3];
        f.input.text=start[i];
        [f.input addTarget:self action:@selector(changed) forControlEvents:UIControlEventEditingChanged];
        if (!self.copyMode && i==1) f.input.keyboardType=UIKeyboardTypeURL;
        if (!self.copyMode && i==2) f.input.textContentType=UITextContentTypeUsername;
        if (i==3) f.input.textContentType=UITextContentTypePassword;
        fields.lastObject.nextInput=f.input; fields.lastObject.input.returnKeyType=UIReturnKeyNext;
        [fields addObject:f];
    }
    self.fields=fields;
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(keyboardFrame:) name:UIKeyboardWillChangeFrameNotification object:nil];
}
- (void)keyboardFrame:(NSNotification *)n {
    if (!self.view.window) return;
    CGRect end=[n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
    self.keyboard=MAX(0,self.view.bounds.size.height-[self.view convertRect:end fromView:nil].origin.y);
    [self.view setNeedsLayout]; [self.view layoutIfNeeded];
    for (KField *field in self.fields) if (field.input.isFirstResponder)
        [self.scroll scrollRectToVisible:CGRectInset(field.frame,0,-16) animated:YES];
}
- (void)changed {
    self.error.text=@"";
    if (self.copyMode) for (int i=0;i<3;i++) {
        UILabel *l=[self.scroll viewWithTag:100+i];
        l.text=[NSString stringWithFormat:@"%lu/%d",(unsigned long)self.fields[i].input.text.length,i==2?60:20];
    }
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=self.view.safeAreaLayoutGuide.layoutFrame;
    CGFloat w=safe.size.width;
    self.bar.frame=box(safe.origin.x,safe.origin.y,w,64);
    self.scroll.frame=box(safe.origin.x,CGRectGetMaxY(self.bar.frame),w,safe.size.height-64);
    self.scroll.contentInset=UIEdgeInsetsMake(0,0,MAX(0,self.keyboard-self.view.safeAreaInsets.bottom),0);
    if (w==self.prevWidth || w<1) return;
    self.prevWidth=w; wipe(self.bar); wipe(self.scroll);
    __weak Editor *weak=self;
    iconButton(self.bar,box(4,8,48,48),@"arrow_back",24,ink(),@"返回",^{ [weak.navigationController popViewControllerAnimated:YES]; });
    label(self.bar,self.copyMode?@"修改首页文字":self.initial?@"编辑连接":@"添加连接",22,0,ink(),box(64,0,w-80,64));
    UIScrollView *s=self.scroll;
    CGFloat y=12;
    if (!self.copyMode) {
        tag(s,@"WEBDAV",mint(),24,y); y+=40;
        label(s,@"连接自己的收藏",24,0,ink(),box(24,y,w-48,32)); y+=50;
    }
    UILabel *h=paragraph(s,self.copyMode?@"标题保留两行，只修改文字内容。字号、颜色与排版保持不变。":@"填写服务器提供的 WebDAV 地址和账号。",14,muted(),24,y,w-48);
    y=CGRectGetMaxY(h.frame)+26;
    for (int i=0;i<self.fields.count;i++) {
        KField *f=self.fields[i]; f.frame=box(24,y,w-48,56); [s addSubview:f]; y+=60;
        if (self.copyMode) { caption(s,@"",12,box(40,y,w-80,18)).tag=100+i; y+=20; }
        else if (i==1||i==2) {
            UILabel *sub=paragraph(s,i==1?@"包含 http:// 或 https://，以及 WebDAV 目录路径":@"匿名访问可留空",12,muted(),40,y,w-72);
            y=CGRectGetMaxY(sub.frame)+4;
        }
        y+=22;
    }
    if (self.copyMode) {
        textButton(s,box(16,y-8,120,40),@"恢复默认文字",NO,^{
            for (int i=0;i<3;i++) { weak.fields[i].input.text=defaultCopy()[i]; [weak.fields[i] setNeedsLayout]; }
            [weak changed];
        }); y+=40;
    }
    self.save=textButton(s,box(24,y,w-48,52),self.copyMode?@"保存":@"保存连接",YES,^{ [weak submit:YES]; }); y+=70;
    if (!self.copyMode) {
        glyph(s,@"lock",15,muted(),24,y+1);
        UILabel *l=paragraph(s,@"密码加密保存在本机钥匙串，保存后点击连接即可浏览。",12,muted(),47,y,w-71);
        y=CGRectGetMaxY(l.frame)+6;
        if (!self.initial) { textButton(s,box(24,y,w-48,42),@"仅本次连接",NO,^{ [weak submit:NO]; }); y+=44; }
    }
    self.error=label(s,@"",13,0,bad(),box(24,y,w-48,48)); self.error.numberOfLines=2;
    s.contentSize=CGSizeMake(w,y+72); [self changed];
}
- (void)fail:(NSString *)message {
    self.error.text=message; [self.scroll scrollRectToVisible:self.error.frame animated:YES];
}
- (void)submit:(BOOL)persist {
    [self.view endEditing:YES];
    NSMutableArray<NSString *> *values=[NSMutableArray array];
    for (KField *f in self.fields) [values addObject:f.input.text?:@""];
    for (int i=0;i<(self.copyMode?3:2);i++) values[i]=[values[i] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (self.copyMode) {
        for (int i=0;i<3;i++) if (!values[i].length || values[i].length>(i==2?60:20)) {
            [self fail:i==2?@"说明文字需填写 1–60 个字符":@"每行标题需填写 1–20 个字符"]; return;
        }
        [defaults() setObject:values forKey:@"libraryCopy"]; [self.navigationController popViewControllerAnimated:YES]; return;
    }
    NSString *address=values[1];
    if (![address hasSuffix:@"/"]) address=[address stringByAppendingString:@"/"];
    NSURL *url=[NSURL URLWithString:address];
    if (!url) url=[NSURL URLWithString:[address stringByAddingPercentEncodingWithAllowedCharacters:NSCharacterSet.URLFragmentAllowedCharacterSet]];
    if (!valid(url)) { [self fail:@"请填写包含 http:// 或 https:// 的 WebDAV 目录地址。"]; return; }
    NSString *user=values[2], *password=values[3];
    if ([user containsString:@":"] || (!user.length && password.length)) { [self fail:@"请检查用户名，用户名不能包含冒号。"]; return; }
    NSString *auth=nil;
    if (user.length) {
        NSData *token=[[NSString stringWithFormat:@"%@:%@",user,password] dataUsingEncoding:NSUTF8StringEncoding];
        auth=[@"Basic " stringByAppendingString:[token base64EncodedStringWithOptions:0]];
    }
    NSString *title=values[0].length?values[0]:url.host;
    if (!persist) {
        Browser *b=[Browser new]; b.root=url; b.folder=url; b.auth=auth; b.libraryName=title;
        [self.navigationController setViewControllers:@[self.navigationController.viewControllers.firstObject,b] animated:YES]; return;
    }
    NSString *old=self.initial[@"key"], *prior=old?readAuth(old):nil;
    BOOL same=[self.initial[@"url"] isEqual:url.absoluteString] && [loginParts(prior)[0] isEqual:user];
    NSString *key=same?old:NSUUID.UUID.UUIDString;
    if (auth && ![auth isEqual:prior]) {
        BOOL ok=NO;
        if (same && prior) {
            NSDictionary *update=@{(__bridge id)kSecValueData:[auth dataUsingEncoding:NSUTF8StringEncoding]};
            ok=SecItemUpdate((__bridge CFDictionaryRef)vault(key),(__bridge CFDictionaryRef)update)==errSecSuccess;
        } else ok=saveAuth(key,auth);
        if (!ok) { [self fail:@"钥匙串写入失败，请检查签名或仅本次连接。"]; return; }
    } else if (auth && !same && !saveAuth(key,auth)) { [self fail:@"无法存储凭据，请检查签名。"]; return; }
    NSDictionary *entry=@{@"key":key,@"title":title,@"url":url.absoluteString,@"basic":@(auth!=nil)};
    NSMutableArray *list=servers().mutableCopy;
    NSUInteger idx=self.initial?[list indexOfObject:self.initial]:NSNotFound;
    if (idx!=NSNotFound) list[idx]=entry; else [list addObject:entry];
    [defaults() setObject:list forKey:@"servers"];
    if (old && !same) eraseConnection(old);
    [self.navigationController popViewControllerAnimated:YES];
}
@end
