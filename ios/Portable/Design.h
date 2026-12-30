// Mirror app/src/main/.../ui/Theme.kt and Components.kt. One Compose dp
// maps to one UIKit point, inside the window's safe area.
#import <QuartzCore/QuartzCore.h>
static UIColor *rgb(unsigned value) {
    return [UIColor colorWithRed:(value>>16)/255.0 green:((value>>8)&255)/255.0 blue:(value&255)/255.0 alpha:1];
}
static UIColor *mint(void) { return rgb(0xA5E6CD); }
static UIColor *dark(void) { return rgb(0x101715); }
static UIColor *panel(void) { return rgb(0x1B2521); }
static UIColor *muted(void) { return rgb(0x94A59D); }
static UIColor *ink(void) { return rgb(0xE9F0EB); }
static UIColor *warm(void) { return rgb(0xE8CBA0); }
static UIColor *rule(void) { return rgb(0x2B3832); }
static UIColor *kpOutline(void) { return rgb(0x61766A); }
static UIColor *bad(void) { return rgb(0xFFB4AB); }
static UIFont *font(CGFloat size,CGFloat weight) { return [UIFont systemFontOfSize:size weight:weight]; }
static CGRect box(CGFloat x,CGFloat y,CGFloat w,CGFloat h) {
    return CGRectMake(x,y,MAX(0,w),MAX(0,h));
}
static void wipe(UIView *v) { for (UIView *s in v.subviews) [s removeFromSuperview]; }
static UIView *tile(UIView *parent,CGRect frame,UIColor *color,CGFloat radius) {
    UIView *v=[[UIView alloc] initWithFrame:frame]; v.backgroundColor=color;
    v.layer.cornerRadius=radius; [parent addSubview:v]; return v;
}
static void edge(UIView *v,UIColor *tint) { v.layer.borderWidth=1; v.layer.borderColor=tint.CGColor; }
static CAGradientLayer *gradient(UIView *parent,NSArray *colors,BOOL diagonal) {
    CAGradientLayer *g=[CAGradientLayer layer];
    g.frame=parent.bounds; g.cornerRadius=parent.layer.cornerRadius;
    g.colors=colors; if (diagonal) { g.startPoint=CGPointZero; g.endPoint=CGPointMake(1,1); }
    [parent.layer insertSublayer:g atIndex:0]; return g;
}
static UILabel *label(UIView *v,NSString *s,CGFloat size,CGFloat weight,UIColor *c,CGRect frame) {
    UILabel *l=[[UILabel alloc] initWithFrame:frame]; l.text=s; l.font=font(size,weight);
    l.textColor=c; l.lineBreakMode=NSLineBreakByTruncatingTail; [v addSubview:l]; return l;
}
static UILabel *caption(UIView *v,NSString *s,CGFloat size,CGRect frame) {
    return label(v,s,size,0,muted(),frame);
}
static CGFloat lines(NSString *s,CGFloat size,CGFloat width) {
    return ceil([s boundingRectWithSize:CGSizeMake(MAX(width,1),CGFLOAT_MAX) options:NSStringDrawingUsesLineFragmentOrigin|NSStringDrawingUsesFontLeading attributes:@{NSFontAttributeName:font(size,0)} context:nil].size.height)+2;
}
static UILabel *paragraph(UIView *v,NSString *s,CGFloat size,UIColor *c,CGFloat x,CGFloat y,CGFloat w) {
    UILabel *l=label(v,s,size,0,c,box(x,y,w,lines(s,size,w))); l.numberOfLines=0; return l;
}
static UIImage *md(NSString *name,CGFloat size) {
    if (!name) return nil;
    UIImage *img=[UIImage imageNamed:[@"md_" stringByAppendingString:name]];
    if (!img.CGImage) return nil;
    return [[UIImage imageWithCGImage:img.CGImage scale:CGImageGetWidth(img.CGImage)/size orientation:UIImageOrientationUp] imageWithRenderingMode:UIImageRenderingModeAlwaysTemplate];
}
static UIImageView *glyph(UIView *v,NSString *name,CGFloat size,UIColor *c,CGFloat x,CGFloat y) {
    UIImageView *iv=[[UIImageView alloc] initWithImage:md(name,size)];
    iv.frame=box(x,y,size,size); iv.tintColor=c; iv.isAccessibilityElement=NO; [v addSubview:iv]; return iv;
}
static UILabel *tag(UIView *v,NSString *s,UIColor *c,CGFloat x,CGFloat y) {
    CGFloat w=ceil([s sizeWithAttributes:@{NSFontAttributeName:font(10,UIFontWeightMedium)}].width)+16;
    UILabel *l=label(v,s,10,UIFontWeightMedium,c,box(x,y,w,22));
    l.backgroundColor=[c colorWithAlphaComponent:0.1]; l.layer.cornerRadius=6;
    l.clipsToBounds=YES; edge(l,[c colorWithAlphaComponent:0.18]); l.textAlignment=NSTextAlignmentCenter; return l;
}
static void rightTag(UIView *v,NSString *s,UIColor *c,CGFloat edgeX,CGFloat y) {
    UILabel *t=tag(v,s,c,0,y); t.center=CGPointMake(edgeX-t.bounds.size.width/2,y+11);
}
typedef void (^KPAction)(void);
static UIButton *hit(UIView *v,CGRect frame,NSString *hint,KPAction block) {
    UIButton *b=[UIButton buttonWithType:UIButtonTypeCustom]; b.frame=frame; b.accessibilityLabel=hint;
    b.tintColor=mint(); b.titleLabel.font=font(14,UIFontWeightMedium);
    [b setTitleColor:mint() forState:UIControlStateNormal];
    [b setTitleColor:[mint() colorWithAlphaComponent:.5] forState:UIControlStateHighlighted];
    if (block) [b addAction:[UIAction actionWithHandler:^(UIAction *a){ block(); }] forControlEvents:UIControlEventTouchUpInside];
    [v addSubview:b]; return b;
}
static UIButton *iconButton(UIView *v,CGRect frame,NSString *name,CGFloat size,UIColor *c,NSString *desc,KPAction block) {
    UIButton *b=hit(v,frame,desc,block); [b setImage:md(name,size) forState:UIControlStateNormal]; b.tintColor=c; return b;
}
static UIButton *textButton(UIView *v,CGRect frame,NSString *name,BOOL filled,KPAction block) {
    UIButton *b=hit(v,frame,name,block); [b setTitle:name forState:UIControlStateNormal];
    if (filled) { b.backgroundColor=mint(); b.layer.cornerRadius=frame.size.height/2;
        [b setTitleColor:rgb(0x10372A) forState:UIControlStateNormal];
        [b setTitleColor:rgb(0x294B3D) forState:UIControlStateHighlighted]; }
    return b;
}
static void empty(UIView *v,CGFloat y,NSString *icon,NSString *title,NSString *desc) {
    CGFloat w=v.bounds.size.width;
    UIView *t=tile(v,box((w-66)/2,y,66,66),panel(),22); glyph(t,icon,30,mint(),18,18);
    label(v,title,16,UIFontWeightMedium,ink(),box(16,y+86,w-32,24)).textAlignment=NSTextAlignmentCenter;
    paragraph(v,desc,14,muted(),28,y+118,w-56).textAlignment=NSTextAlignmentCenter;
}
static NSString *sizeLabel(NSNumber *value) {
    if (!value || value.longLongValue<0) return @"大小未知";
    double n=value.doubleValue;
    for (NSString *unit in @[@"B",@"KB",@"MB",@"GB"]) {
        if (n<1024 || [unit isEqual:@"GB"]) return [NSString stringWithFormat:[unit isEqual:@"B"]?@"%.0f %@":@"%.2f %@",n,unit];
        n/=1024;
    }
    return @"大小未知";
}
static NSString *displayTime(double seconds) {
    if (!isfinite(seconds)||seconds<0) return @"--:--";
    long t=(long)seconds;
    if (t>=3600) return [NSString stringWithFormat:@"%ld:%02ld:%02ld",t/3600,t/60%60,t%60];
    return [NSString stringWithFormat:@"%02ld:%02ld",t/60,t%60];
}
static NSArray *defaultCopy(void) { return @[@"把你的媒体库",@"带在身边。",@"连接 WebDAV，从自己的收藏开始。"]; }
static NSArray *homeCopy(void) { return [defaults() arrayForKey:@"libraryCopy"]?:defaultCopy(); }
static NSArray *servers(void) { return [defaults() arrayForKey:@"servers"]?:@[]; }
static NSDictionary *server(NSString *key) {
    for (NSDictionary *s in servers()) if ([s[@"key"] isEqual:key]) return s; return nil;
}
static NSArray *history(void) {
    NSArray *records=[defaults() arrayForKey:@"watchHistory"];
    if (!records) {
        NSDictionary *last=[defaults() dictionaryForKey:@"resume"];
        records=last?@[last]:@[];
        [defaults() setObject:records forKey:@"watchHistory"];
        [defaults() removeObjectForKey:@"resume"];
    }
    return records;
}
static NSDictionary *watched(NSString *key,NSURL *url) {
    if (key) for (NSDictionary *r in history())
        if ([r[@"key"] isEqual:key] && [r[@"url"] isEqual:url.absoluteString]) return r;
    return nil;
}
static void saveRecord(NSString *key,NSURL *url,double position,double total,BOOL complete) {
    if (!key || total<=0 || !isfinite(total) || !isfinite(position) || position<0) return;
    NSMutableArray *items=history().mutableCopy;
    NSDictionary *previous=watched(key,url);
    if (previous) [items removeObject:previous];
    [items insertObject:@{@"key":key,@"url":url.absoluteString,@"seconds":@(complete?total:MIN(position,total)),@"total":@(total),
                           @"updated":NSDate.date,@"completed":@(complete)} atIndex:0];
    if (items.count>500) [items removeObjectsInRange:NSMakeRange(500,items.count-500)];
    [defaults() setObject:items forKey:@"watchHistory"];
}
static void confirm(UIViewController *vc,NSString *title,NSString *body,NSString *verb,KPAction go) {
    UIAlertController *a=[UIAlertController alertControllerWithTitle:title message:body preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:verb style:UIAlertActionStyleDestructive handler:^(UIAlertAction *action){go();}]];
    [vc presentViewController:a animated:YES completion:nil];
}
static void openLink(NSString *url) {
    [UIApplication.sharedApplication openURL:[NSURL URLWithString:url] options:@{} completionHandler:nil];
}

// Outlined fields animate the caption into the cutout as focus changes.
@interface KField : UIView <UITextFieldDelegate>
@property(nonatomic,strong) UITextField *input;
@property(nonatomic,strong) UILabel *captionView;
@property(nonatomic,copy) NSString *hint;
@property(nonatomic,strong) UIButton *eye;
@property(nonatomic,weak) UITextField *nextInput;
@property(nonatomic) BOOL secret;
@end
@implementation KField
- (instancetype)initWithLabel:(NSString *)name hint:(NSString *)hint secure:(BOOL)secret {
    if ((self=[super initWithFrame:CGRectZero])) {
        self.backgroundColor=dark(); self.layer.cornerRadius=4; _hint=hint; _secret=secret;
        _input=[UITextField new]; _input.textColor=ink(); _input.font=font(16,0);
        _input.autocapitalizationType=UITextAutocapitalizationTypeNone; _input.autocorrectionType=UITextAutocorrectionTypeNo;
        _input.smartQuotesType=UITextSmartQuotesTypeNo; _input.smartDashesType=UITextSmartDashesTypeNo;
        _input.secureTextEntry=secret; _input.delegate=self; _input.accessibilityLabel=name;
        _input.returnKeyType=UIReturnKeyDone; [self addSubview:_input];
        if (secret) {
            __weak KField *weak=self;
            _eye=iconButton(self,CGRectZero,@"visibility",24,muted(),@"显示密码",^{
                UITextField *t=weak.input; NSString *value=t.text;
                t.secureTextEntry=!t.secureTextEntry; t.text=value;
                [weak.eye setImage:md(t.secureTextEntry?@"visibility":@"visibility_off",24) forState:UIControlStateNormal];
                weak.eye.accessibilityLabel=t.secureTextEntry?@"显示密码":@"隐藏密码";
            });
        }
        _captionView=caption(self,name,16,CGRectZero); _captionView.backgroundColor=dark();
        _captionView.textAlignment=NSTextAlignmentCenter;
        [self addGestureRecognizer:[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(focus)]];
        self.gestureRecognizers.firstObject.cancelsTouchesInView=NO;
    } return self;
}
- (void)focus { [self.input becomeFirstResponder]; }
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat w=self.bounds.size.width;
    BOOL active=self.input.isFirstResponder,up=active||self.input.text.length;
    self.layer.borderColor=(active?mint():kpOutline()).CGColor; self.layer.borderWidth=active?2:1;
    self.input.frame=box(16,2,w-(self.secret?70:32),52); self.eye.frame=box(w-48,4,48,48);
    self.input.attributedPlaceholder=[[NSAttributedString alloc] initWithString:active?self.hint:@"" attributes:@{NSForegroundColorAttributeName:muted()}];
    self.captionView.textColor=active?mint():muted(); self.captionView.font=font(up?12:16,0);
    self.captionView.frame=box(12,up?-9:16,[self.captionView sizeThatFits:CGSizeMake(w,24)].width+8,up?18:24);
}
- (void)textFieldDidBeginEditing:(UITextField *)t {
    [self setNeedsLayout]; UIScrollView *scroll=(UIScrollView *)self.superview;
    if ([scroll isKindOfClass:UIScrollView.class]) [scroll scrollRectToVisible:CGRectInset(self.frame,0,-16) animated:YES];
}
- (void)textFieldDidEndEditing:(UITextField *)t { [self setNeedsLayout]; }
- (BOOL)textFieldShouldReturn:(UITextField *)t {
    if (self.nextInput) [self.nextInput becomeFirstResponder]; else [t resignFirstResponder]; return YES;
}
@end
