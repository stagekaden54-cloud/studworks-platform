#import <UIKit/UIKit.h>
#import <objc/runtime.h>

static UIWindowScene* StudworksActiveScene = nil;
static IMP StudworksOriginalInitWithFrame = NULL;

static BOOL StudworksIsAppScene(UIWindowScene* scene) {
    return scene != nil && [scene.session.role isEqualToString:UIWindowSceneSessionRoleApplication];
}

static void StudworksAttachWindow(UIWindow* window, UIWindowScene* scene) {
    if (window == nil || !StudworksIsAppScene(scene)) {
        return;
    }
    window.windowScene = scene;
    window.frame = scene.coordinateSpace.bounds;
    window.hidden = NO;
    [window makeKeyAndVisible];
}

static void StudworksAttachWindows(UIWindowScene* scene) {
    if (!StudworksIsAppScene(scene)) {
        return;
    }
    StudworksActiveScene = scene;
    NSMutableArray<UIWindow*>* windows = [NSMutableArray array];
    [windows addObjectsFromArray:scene.windows];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    [windows addObjectsFromArray:UIApplication.sharedApplication.windows];
#pragma clang diagnostic pop
    for (UIWindow* window in windows) {
        StudworksAttachWindow(window, scene);
    }
}

static UIWindow* StudworksInitWithFrame(UIWindow* self, SEL cmd, CGRect frame) {
    UIWindow* window = ((UIWindow * (*)(id, SEL, CGRect))StudworksOriginalInitWithFrame)(self, cmd, frame);
    if (StudworksActiveScene != nil) {
        window.windowScene = StudworksActiveScene;
    }
    return window;
}

@interface StudworksSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation StudworksSceneDelegate
- (void)scene:(UIScene*)scene
    willConnectToSession:(UISceneSession*)session
                 options:(UISceneConnectionOptions*)connectionOptions {
    (void)session;
    (void)connectionOptions;
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        StudworksActiveScene = (UIWindowScene*)scene;
        StudworksAttachWindows(StudworksActiveScene);
    }
}

- (void)sceneDidBecomeActive:(UIScene*)scene {
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        StudworksAttachWindows((UIWindowScene*)scene);
    }
}
@end

__attribute__((constructor)) static void StudworksInstallSceneObserver(void) {
    Method method = class_getInstanceMethod([UIWindow class], @selector(initWithFrame:));
    StudworksOriginalInitWithFrame = method_getImplementation(method);
    method_setImplementation(method, (IMP)StudworksInitWithFrame);
    dispatch_async(dispatch_get_main_queue(), ^{
      __block NSInteger ticks = 0;
      [NSTimer scheduledTimerWithTimeInterval:0.25
                                      repeats:YES
                                        block:^(NSTimer* timer) {
                                          ticks += 1;
                                          if (StudworksActiveScene != nil) {
                                              StudworksAttachWindows(StudworksActiveScene);
                                          }
                                          if (ticks >= 16) {
                                              [timer invalidate];
                                          }
                                        }];
    });
}
