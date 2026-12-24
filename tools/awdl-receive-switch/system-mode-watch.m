#import <Foundation/Foundation.h>
@interface SFAirDropDiscoveryController : NSObject
- (NSInteger)discoverableMode;
- (void)setDelegate:(id)delegate;
- (void)invalidate;
@end

@interface ModeObserver : NSObject
@property NSInteger prior;
@end
@implementation ModeObserver
- (void)discoveryControllerSettingsDidChange:(SFAirDropDiscoveryController *)sender {
    NSInteger mode = [sender discoverableMode];
    if (mode == self.prior) return;
    self.prior = mode;
    printf("%ld\n", (long)mode);
    fflush(stdout);
}
@end

int main(void) {
    @autoreleasepool {
        ModeObserver *observer = [ModeObserver new];
        observer.prior = -1;
        SFAirDropDiscoveryController *controller = [SFAirDropDiscoveryController new];
        [controller setDelegate:observer];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.25]];
        [observer discoveryControllerSettingsDidChange:controller];
        while (YES) { @autoreleasepool {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:2]];
            [observer discoveryControllerSettingsDidChange:controller];
        }}
    }
}
