#include "MicPermission.h"

#include <TargetConditionals.h>
#include <juce_events/juce_events.h>

#if ! TARGET_OS_IPHONE
#import <AVFoundation/AVFoundation.h>
#endif

namespace guitar_dsp::app::mic {

#if TARGET_OS_IPHONE

Access status() { return Access::Granted; }
void request(std::function<void(bool)> done) { if (done) done(true); }

#else

Access status() {
    switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]) {
        case AVAuthorizationStatusAuthorized:    return Access::Granted;
        case AVAuthorizationStatusNotDetermined: return Access::NotAsked;
        default:                                 return Access::Denied;   // denied or restricted
    }
}

void request(std::function<void(bool)> done) {
    auto cb = std::make_shared<std::function<void(bool)>>(std::move(done));
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) {
        const bool g = granted;
        juce::MessageManager::callAsync([cb, g] { if (*cb) (*cb)(g); });
    }];
}

#endif

} // namespace guitar_dsp::app::mic
