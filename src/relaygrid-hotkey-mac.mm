#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>

namespace {
NSURL *relayGridURL;

OSStatus openRelayGrid(EventHandlerCallRef, EventRef event, void *)
{
    EventHotKeyID identifier{};
    if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                          nullptr, sizeof(identifier), nullptr, &identifier) != noErr
        || identifier.signature != 'RlGr' || identifier.id != 1)
        return eventNotHandledErr;

    dispatch_async(dispatch_get_main_queue(), ^{
        const auto configuration = [NSWorkspaceOpenConfiguration configuration];
        configuration.activates = YES;
        [NSWorkspace.sharedWorkspace openApplicationAtURL:relayGridURL
            configuration:configuration completionHandler:^(NSRunningApplication *, NSError *error) {
                if (error)
                    NSLog(@"Unable to open RelayGrid: %@", error.localizedDescription);
            }];
    });
    return noErr;
}
}

int main(int argc, const char *argv[])
{
    @autoreleasepool {
        if (argc < 1)
            return 1;
        NSURL *executable = [NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[0]]];
        relayGridURL = [[[executable URLByDeletingLastPathComponent]
                         URLByDeletingLastPathComponent] URLByDeletingLastPathComponent];

        const EventTypeSpec eventType{kEventClassKeyboard, kEventHotKeyPressed};
        EventHandlerRef handler = nullptr;
        if (InstallApplicationEventHandler(&openRelayGrid, 1, &eventType, nullptr, &handler) != noErr)
            return 1;

        EventHotKeyRef hotkey = nullptr;
        const EventHotKeyID identifier{'RlGr', 1};
        if (RegisterEventHotKey(kVK_ANSI_R, cmdKey | optionKey, identifier,
                               GetApplicationEventTarget(), 0, &hotkey) != noErr) {
            RemoveEventHandler(handler);
            return 1;
        }

        CFRunLoopRun();
        UnregisterEventHotKey(hotkey);
        RemoveEventHandler(handler);
    }
    return 0;
}
