// UIKit harness for the actual iOS progress control. Media seeks are
// tested separately in playback_test.c using the same coordinate mapping.
#import "../Portable/WhiteBar.h"

@interface SeekHost : UIViewController
@property(nonatomic,strong) WhiteBar *bar;
@property(nonatomic,strong) UIView *panel;
@property(nonatomic,strong) UILabel *output;
@property(nonatomic) NSInteger commits;
@end
@implementation SeekHost
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor=UIColor.blackColor;
    self.output=[UILabel new]; self.output.textColor=UIColor.whiteColor;
    self.output.accessibilityIdentifier=@"committed"; self.output.text=@"0 0";
    [self.view addSubview:self.output];
    self.panel=[UIView new]; [self.view addSubview:self.panel];
    self.bar=[WhiteBar new]; self.bar.duration=120; self.bar.trackColor=UIColor.grayColor;
    self.bar.ranges=@[@[@0,@25],@[@60,@90]];
    self.bar.isAccessibilityElement=YES; self.bar.accessibilityIdentifier=@"playbackProgress";
    self.bar.accessibilityLabel=@"Progress";
    [self.bar addTarget:self action:@selector(slide) forControlEvents:UIControlEventValueChanged];
    [self.panel addSubview:self.bar];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect frame=self.view.safeAreaLayoutGuide.layoutFrame;
    BOOL full=frame.size.width>frame.size.height;
    UIEdgeInsets safe=self.view.safeAreaInsets;
    KPPanelEdges edges=kpPanelEdges(self.view.bounds.size.width,safe.left,safe.right,full);
    KPGeometry g=playerGeometry(edges.width,full,full);
    self.output.frame=CGRectMake(CGRectGetMinX(frame)+20,CGRectGetMinY(frame)+10,200,40);
    self.panel.frame=CGRectMake(0,CGRectGetMaxY(frame)-g.panelHeight,self.view.bounds.size.width,g.panelHeight);
    self.bar.frame=CGRectMake(edges.trackLeft,kpSeekBarTop(g,full),edges.trackWidth,44);
}
- (void)slide {
    self.commits++;
    self.output.text=[NSString stringWithFormat:@"%ld %.3f",(long)self.commits,self.bar.now];
}
@end

@interface HostDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation HostDelegate
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)opts {
    self.window=[[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController=[SeekHost new]; [self.window makeKeyAndVisible];
    return YES;
}
@end
int main(int argc,char **argv) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass(HostDelegate.class)); }
}
