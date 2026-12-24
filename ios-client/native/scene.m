#import <UIKit/UIKit.h>

static UIWindowScene *StudworksActiveScene = nil;
static UIWindow *StudworksActiveWindow = nil;

static BOOL StudworksIsAppScene(UIWindowScene *scene) {
    return scene != nil &&
           [scene.session.role isEqualToString:UIWindowSceneSessionRoleApplication];
}

static void StudworksAttachWindows(UIWindowScene *scene) {
    if (!StudworksIsAppScene(scene)) {
        return;
    }
    StudworksActiveScene = scene;
    CGRect bounds = scene.effectiveGeometry.coordinateSpace.bounds;
    NSMutableArray<UIWindow *> *windows = [NSMutableArray array];
    [windows addObjectsFromArray:scene.windows];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    [windows addObjectsFromArray:UIApplication.sharedApplication.windows];
#pragma clang diagnostic pop
    if (StudworksActiveWindow != nil && ![windows containsObject:StudworksActiveWindow]) {
        [windows addObject:StudworksActiveWindow];
    }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    NSUInteger appWindows = UIApplication.sharedApplication.windows.count;
#pragma clang diagnostic pop
    (void)appWindows;
    for (UIWindow *window in windows) {
        window.windowScene = scene;
        window.frame = bounds;
        window.hidden = NO;
        [window makeKeyAndVisible];
        [window layoutIfNeeded];
    }
}

@interface StudworksSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow *window;
@end

@implementation StudworksSceneDelegate
- (void)scene:(UIScene *)scene
    willConnectToSession:(UISceneSession *)session
                 options:(UISceneConnectionOptions *)connectionOptions {
    (void)session;
    (void)connectionOptions;
    if (![scene isKindOfClass:[UIWindowScene class]]) {
        return;
    }
    StudworksAttachWindows((UIWindowScene *)scene);
}

- (void)sceneDidBecomeActive:(UIScene *)scene {
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        StudworksAttachWindows((UIWindowScene *)scene);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.3 * NSEC_PER_SEC)),
                       dispatch_get_main_queue(), ^{
                         StudworksAttachWindows((UIWindowScene *)scene);
                       });
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.0 * NSEC_PER_SEC)),
                       dispatch_get_main_queue(), ^{
                         StudworksAttachWindows((UIWindowScene *)scene);
                       });
    }
}
@end

static void StudworksStartAttachTimer(void) {
    __block NSInteger ticks = 0;
    [NSTimer scheduledTimerWithTimeInterval:0.25
                                    repeats:YES
                                      block:^(NSTimer *timer) {
                                        ticks += 1;
                                        if (StudworksActiveScene != nil) {
                                            StudworksAttachWindows(StudworksActiveScene);
                                        }
                                        if (ticks >= 12) {
                                            [timer invalidate];
                                        }
                                      }];
}

__attribute__((constructor)) static void StudworksInstallSceneObserver(void) {
    dispatch_async(dispatch_get_main_queue(), ^{
      StudworksStartAttachTimer();
    });
    [[NSNotificationCenter defaultCenter]
        addObserverForName:UIWindowDidBecomeVisibleNotification
                    object:nil
                     queue:nil
                usingBlock:^(NSNotification *note) {
                  if ([note.object isKindOfClass:[UIWindow class]]) {
                      StudworksActiveWindow = (UIWindow *)note.object;
                  }
                  if (StudworksActiveScene != nil) {
                      StudworksAttachWindows(StudworksActiveScene);
                  }
                }];
    [[NSNotificationCenter defaultCenter]
        addObserverForName:UISceneWillConnectNotification
                    object:nil
                     queue:nil
                usingBlock:^(NSNotification *note) {
                  id object = note.object;
                  if ([object isKindOfClass:[UIWindowScene class]]) {
                      StudworksAttachWindows((UIWindowScene *)object);
                      dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.5 * NSEC_PER_SEC)),
                                     dispatch_get_main_queue(), ^{
                                       StudworksAttachWindows((UIWindowScene *)object);
                                     });
                  }
                }];
}
