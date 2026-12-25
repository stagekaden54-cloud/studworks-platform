#include "studworks/ios_support.hpp"

#import <TargetConditionals.h>

#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#endif

namespace studworks {

void ios_safe_insets(float& left, float& top, float& right, float& bottom) {
    left = top = right = bottom = 0;
#if TARGET_OS_IPHONE
    UIWindow* window = nil;
    if (@available(iOS 13.0, *)) {
        for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
            if (scene.activationState != UISceneActivationStateForegroundActive &&
                scene.activationState != UISceneActivationStateForegroundInactive) {
                continue;
            }
            if (![scene isKindOfClass:[UIWindowScene class]]) {
                continue;
            }
            UIWindowScene* window_scene = (UIWindowScene*)scene;
            window = window_scene.windows.firstObject;
            if (window) {
                break;
            }
        }
    }
    if (!window) {
        window = UIApplication.sharedApplication.windows.firstObject;
    }
    if (!window) {
        return;
    }
    const UIEdgeInsets insets = window.safeAreaInsets;
    left = static_cast<float>(insets.left);
    top = static_cast<float>(insets.top);
    right = static_cast<float>(insets.right);
    bottom = static_cast<float>(insets.bottom);
#endif
}

}  // namespace studworks
