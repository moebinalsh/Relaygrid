#include "desktop-mac.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <algorithm>
#include <memory>

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <dispatch/dispatch.h>

namespace {
QString nativeString(NSString *value)
{
    return value ? QString::fromNSString(value) : QString();
}

QImage windowImage(CGImageRef image)
{
    const auto width = CGImageGetWidth(image);
    const auto height = CGImageGetHeight(image);
    if (!width || !height || width > 2048 || height > 1536)
        return {};
    QImage result(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    if (result.isNull())
        return {};
    const auto colors = CGColorSpaceCreateDeviceRGB();
    if (!colors)
        return {};
    const auto context = CGBitmapContextCreate(result.bits(), width, height, 8,
                                               result.bytesPerLine(), colors,
                                               kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(colors);
    if (!context)
        return {};
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
    CGContextRelease(context);
    return result;
}
}

QJsonArray macDesktopWindows()
{
    @autoreleasepool {
        NSArray<NSDictionary *> *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(
            kCGWindowListOptionAll | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
        QJsonArray result;
        for (NSDictionary *window in windows) {
            if ([window[(__bridge NSString *)kCGWindowLayer] integerValue] != 0)
                continue;
            const int owner = [window[(__bridge NSString *)kCGWindowOwnerPID] intValue];
            const quint32 id = [window[(__bridge NSString *)kCGWindowNumber] unsignedIntValue];
            if (owner <= 1 || !id)
                continue;
            const auto app = [NSRunningApplication runningApplicationWithProcessIdentifier:owner];
            const auto name = nativeString(window[(__bridge NSString *)kCGWindowOwnerName]);
            result.append(QJsonObject{{"pid", owner}, {"stableId", QString::number(id)},
                                      {"address", QString("0x%1").arg(id, 0, 16)}, {"mapped", true},
                                      {"class", nativeString(app.bundleIdentifier)}, {"initialClass", name}});
        }
        return result;
    }
}

bool macCaptureAllowed() { return CGPreflightScreenCaptureAccess(); }
bool macRequestCaptureAccess() { return CGRequestScreenCaptureAccess(); }
bool macReduceMotion() { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

QImage macCaptureWindow(quint32 windowId, int owner, QString &error)
{
    @autoreleasepool {
        struct Capture {
            QImage image;
            QString error;
        };
        const auto result = std::make_shared<Capture>();
        const auto completed = dispatch_semaphore_create(0);
        [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:NO
            completionHandler:^(SCShareableContent *content, NSError *failure) {
                SCWindow *match = nil;
                for (SCWindow *window in content.windows) {
                    if (window.windowID == windowId && window.owningApplication.processID == owner) {
                        match = window;
                        break;
                    }
                }
                if (!match) {
                    result->error = failure ? nativeString(failure.localizedDescription)
                        : QCoreApplication::translate("Backend", "The terminal window is no longer available.");
                    dispatch_semaphore_signal(completed);
                    return;
                }
                auto filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:match];
                auto configuration = [[SCStreamConfiguration alloc] init];
                const auto frame = match.frame;
                const double scale = std::min({1.0, 1920.0 / std::max(1.0, frame.size.width),
                                                   1080.0 / std::max(1.0, frame.size.height)});
                configuration.width = std::max(2.0, frame.size.width * scale);
                configuration.height = std::max(2.0, frame.size.height * scale);
                configuration.showsCursor = NO;
                [SCScreenshotManager captureImageWithFilter:filter configuration:configuration
                    completionHandler:^(CGImageRef image, NSError *captureFailure) {
                        if (image)
                            result->image = windowImage(image);
                        if (captureFailure)
                            result->error = nativeString(captureFailure.localizedDescription);
                        dispatch_semaphore_signal(completed);
                    }];
            }];
        if (dispatch_semaphore_wait(completed, dispatch_time(DISPATCH_TIME_NOW, 1800 * NSEC_PER_MSEC))) {
            error = QCoreApplication::translate("Backend", "macOS did not return a terminal preview in time.");
            return {};
        }
        error = result->error;
        return result->image;
    }
}

bool macActivateTerminal(int owner)
{
    @autoreleasepool {
        NSRunningApplication *application = [NSRunningApplication runningApplicationWithProcessIdentifier:owner];
        return [application activateWithOptions:0];
    }
}
