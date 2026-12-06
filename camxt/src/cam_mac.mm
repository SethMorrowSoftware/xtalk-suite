/*
 * cam_mac.mm
 * ----------------------------------------------------------------------------
 * The macOS privacy question, for src/cam_shim.cpp. Since macOS 10.14 an
 * application may use a camera only when the person has said yes, and the
 * system CLOSES an application that opens one without saying why it wants
 * it (an NSCameraUsageDescription in its Info.plist). openpnp-capture asks
 * nothing and checks nothing, so the shim asks here first and refuses an
 * open with a sentence in every case but "granted".
 *
 * The numbers are cam_shim.cpp's CMX_PERMISSION_.
 * ----------------------------------------------------------------------------
 */

#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>

extern "C" int cmx_mac_permission(void)
{
    @autoreleasepool {
        if (@available(macOS 10.14, *)) {
            id why = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"NSCameraUsageDescription"];
            if (why == nil) return 4;
            switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo]) {
            case AVAuthorizationStatusAuthorized: return 0;
            case AVAuthorizationStatusNotDetermined: return 1;
            case AVAuthorizationStatusDenied: return 2;
            case AVAuthorizationStatusRestricted: return 3;
            }
            return 2;
        }
        return 0; /* before 10.14 there is no question */
    }
}

/* Puts the system's question in front of the person. The answer arrives on
 * a queue of the system's and is only noted by it: nothing of ours runs
 * there (suite rule 1). The stack asks cmx_permission again later. */
extern "C" void cmx_mac_request(void)
{
    @autoreleasepool {
        if (@available(macOS 10.14, *)) {
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                                     completionHandler:^(BOOL granted) {
                                       (void)granted;
                                     }];
        }
    }
}
