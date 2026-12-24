#import <AppKit/AppKit.h>
#import <CoreLocation/CoreLocation.h>
#import <CoreWLAN/CoreWLAN.h>
#import <Security/Security.h>
#include <unistd.h>

// Launch through LaunchServices so CoreWLAN has an explicitly authorized app identity.
@interface Recovery : NSObject <NSApplicationDelegate, CLLocationManagerDelegate>
@property CLLocationManager *location;
@property NSString *output;
@property NSString *mode;
@property NSDictionary *config;
@property BOOL started;
@end
@implementation Recovery
- (void)save:(NSDictionary *)value {
 NSData *data=[NSJSONSerialization dataWithJSONObject:value options:NSJSONWritingPrettyPrinted error:nil];
 [data writeToFile:self.output options:NSDataWritingAtomic error:nil];
}
- (void)finish:(NSDictionary *)value {
 [self save:value];
 dispatch_async(dispatch_get_main_queue(),^{[NSApp terminate:nil];});
}
- (void)applicationDidFinishLaunching:(NSNotification *)notice {
 NSArray *args=NSProcessInfo.processInfo.arguments;
 if(args.count!=4){[NSApp terminate:nil];return;}
 self.mode=args[1];self.output=args[2];
 if([self.mode isEqualToString:@"--preflight"]){self.config=@{@"ssid":args[3]};}
 else if([self.mode isEqualToString:@"--armed"]||[self.mode isEqualToString:@"--configure"]){
  char line[8193];
  if(!fgets(line,sizeof(line),stdin)||!strchr(line,'\n')){[self finish:@{@"error":@"invalid_stdin"}];return;}
  NSDictionary *c=[NSJSONSerialization JSONObjectWithData:[[NSString stringWithUTF8String:line] dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
  memset(line,0,sizeof(line));
  if(![c isKindOfClass:NSDictionary.class]||![c[@"ssid"] isKindOfClass:NSString.class]||![c[@"password"] isKindOfClass:NSString.class]){[self finish:@{@"error":@"invalid_config"}];return;}
  self.config=c;
 }else{[NSApp terminate:nil];return;}
 self.location=[CLLocationManager new];self.location.delegate=self;
 [self save:@{@"phase":@"authorization",@"authorization":@(self.location.authorizationStatus)}];
 if(self.location.authorizationStatus==kCLAuthorizationStatusNotDetermined){
  [NSApp activateIgnoringOtherApps:YES];[self.location requestWhenInUseAuthorization];
 }else [self locationManagerDidChangeAuthorization:self.location];
 [NSTimer scheduledTimerWithTimeInterval:180 repeats:NO block:^(NSTimer *t){[self finish:@{@"error":@"app_deadline"}];}];
}
- (void)locationManagerDidChangeAuthorization:(CLLocationManager *)manager {
 CLAuthorizationStatus status=manager.authorizationStatus;
 if(status==kCLAuthorizationStatusNotDetermined||self.started)return;
 self.started=YES;
 if(status!=kCLAuthorizationStatusAuthorizedAlways){[self finish:@{@"error":@"location_not_authorized",@"authorization":@(status)}];return;}
 dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
  @autoreleasepool{
   CWInterface *iface=[[CWWiFiClient sharedWiFiClient] interfaceWithName:@"en0"];
   NSError *error=nil;CWNetwork *target=nil;
   NSString *original=iface.bssid;
   if(!original.length||![iface.ssid isEqualToString:self.config[@"ssid"]]){[self finish:@{@"error":@"original_connection_unavailable"}];return;}
   NSSet *networks=[iface scanForNetworksWithSSID:[self.config[@"ssid"] dataUsingEncoding:NSUTF8StringEncoding] error:&error];
   // Same SSID can advertise multiple bands; retain the AP that actually worked.
   for(CWNetwork *n in networks)if([n.ssid isEqualToString:self.config[@"ssid"]]&&[n.bssid caseInsensitiveCompare:original]==NSOrderedSame&&n.bssid.length)target=n;
   if(!target){[self finish:@{@"error":@"network_identity_unavailable",@"scan_error":@(error.code),@"authorization":@(status)}];return;}
   NSMutableDictionary *query=[@{(__bridge id)kSecClass:(__bridge id)kSecClassGenericPassword,(__bridge id)kSecAttrService:@"org.unopco.awdl.capture-recovery",(__bridge id)kSecAttrAccount:self.config[@"ssid"]} mutableCopy];
   if([self.mode isEqualToString:@"--configure"]){
    NSString *password=nil;
    OSStatus found=CWKeychainFindWiFiPassword(kCWKeychainDomainSystem,[self.config[@"ssid"] dataUsingEncoding:NSUTF8StringEncoding],&password);
    if(found!=errSecSuccess||!password.length){[self finish:@{@"error":@"system_keychain_read_failed",@"status":@(found)}];return;}
    NSData *secret=[password dataUsingEncoding:NSUTF8StringEncoding];
    NSMutableDictionary *item=[query mutableCopy];item[(__bridge id)kSecValueData]=secret;
    item[(__bridge id)kSecAttrLabel]=@"AWDL Capture Recovery Wi-Fi";
    // Legacy macOS keychain items grant the creating app access by default.
    OSStatus saved=SecItemAdd((__bridge CFDictionaryRef)item,NULL);
    if(saved==errSecDuplicateItem)saved=SecItemUpdate((__bridge CFDictionaryRef)query,(__bridge CFDictionaryRef)@{(__bridge id)kSecValueData:secret});
    password=nil;secret=nil;
    [self finish:@{@"phase":saved==errSecSuccess?@"configured":@"configuration_failed",@"configured":@(saved==errSecSuccess),@"status":@(saved),@"credential_store":@"application_keychain"}];return;
   }
   if(![self.mode isEqualToString:@"--preflight"]){
    query[(__bridge id)kSecReturnData]=@YES;query[(__bridge id)kSecMatchLimit]=(__bridge id)kSecMatchLimitOne;
    CFTypeRef result=NULL;OSStatus found=SecItemCopyMatching((__bridge CFDictionaryRef)query,&result);
    NSData *data=CFBridgingRelease(result);
    NSString *password=found==errSecSuccess?[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]:nil;
    if(!password.length){[self finish:@{@"error":@"application_keychain_unavailable",@"status":@(found)}];return;}
    NSMutableDictionary *config=[self.config mutableCopy];config[@"password"]=password;self.config=config;
   }
   NSDictionary *ready=@{@"phase":@"ready",@"network_identity_verified":@YES,@"authorization":@(status),@"channel":@(target.wlanChannel.channelNumber),@"credential_source":@"application_keychain"};
   if([self.mode isEqualToString:@"--preflight"]){[self finish:ready];return;}
   [self save:ready];
   NSString *gate=[self.output stringByAppendingString:@".go"];
   NSDate *deadline=[NSDate dateWithTimeIntervalSinceNow:110];
   while(![[NSFileManager defaultManager] fileExistsAtPath:gate]&&deadline.timeIntervalSinceNow>0)[NSThread sleepForTimeInterval:.2];
   if(![[NSFileManager defaultManager] fileExistsAtPath:gate]){[self finish:@{@"error":@"capture_gate_timeout"}];return;}
   NSMutableArray *attempts=[NSMutableArray array];
   for(unsigned attempt=0;attempt<3;++attempt){
    error=nil;
    BOOL joined=[iface associateToNetwork:target password:self.config[@"password"] error:&error];
    [attempts addObject:@{@"joined":@(joined),@"error":@(error.code)}];
    [self save:@{@"phase":@"association",@"attempts":attempts}];
    if(joined){
     for(unsigned n=0;n<20;++n){
      if([iface.ssid isEqualToString:self.config[@"ssid"]]&&[iface.bssid isEqualToString:target.bssid]){
       self.config=nil;[self finish:@{@"phase":@"associated",@"association_verified":@YES,@"attempts":attempts}];return;
      }
      [NSThread sleepForTimeInterval:1];
     }
    }
    [NSThread sleepForTimeInterval:2];
   }
   self.config=nil;[self finish:@{@"error":@"association_failed",@"attempts":attempts}];
  }
 });
}
@end
int main(int argc,char **argv){@autoreleasepool{
 NSApplication *app=[NSApplication sharedApplication];
 [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
 Recovery *delegate=[Recovery new];app.delegate=delegate;[app run];
}}
