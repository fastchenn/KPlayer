#import "Network.h"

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

#import "Design.h"
#import "Watch.h"
#import "Browser.h"
#import "Editor.h"
#import "Home.h"

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation AppDelegate
@end

@interface KPSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation KPSceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    if (![scene isKindOfClass:UIWindowScene.class]) return;
    UIWindow *w=[[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:[Home new]];
    [nav setNavigationBarHidden:YES animated:NO];
    w.tintColor=mint(); w.backgroundColor=dark(); w.overrideUserInterfaceStyle=UIUserInterfaceStyleDark;
    w.rootViewController=nav; self.window=w; [w makeKeyAndVisible];
}
@end
int main(int argc,char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass(AppDelegate.class)); }
}
