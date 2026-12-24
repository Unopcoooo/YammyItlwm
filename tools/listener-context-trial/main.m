// SPDX-License-Identifier: GPL-2.0-or-later
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <unistd.h>
static id jsonValue(id obj) {
    if([obj isKindOfClass:[NSData class]]) {
        const unsigned char *b=[obj bytes];NSMutableString *s=[NSMutableString string];
        for(NSUInteger i=0;i<[obj length];++i)[s appendFormat:@"%02x",b[i]];
        return @{@"hex":s,@"bytes":@([obj length])};
    }
    if([obj isKindOfClass:[NSDictionary class]]) {
        NSMutableDictionary *d=[NSMutableDictionary dictionary];
        for(id k in obj)d[k]=jsonValue(obj[k]);return d;
    }
    if([obj isKindOfClass:[NSArray class]]) {
        NSMutableArray *a=[NSMutableArray array];for(id v in obj)[a addObject:jsonValue(v)];return a;
    }
    return obj?:[NSNull null];
}
static id readProperty(io_service_t service,CFStringRef key) {
    return CFBridgingRelease(IORegistryEntryCreateCFProperty(service,key,kCFAllocatorDefault,0));
}
int main(int argc,const char **argv) {
    @autoreleasepool {
        if(argc!=2 || (strcmp(argv[1],"--system-status") && strcmp(argv[1],"--system-receive") && strcmp(argv[1],"--system-receive-149") && strcmp(argv[1],"--status") && strcmp(argv[1],"--run") && strcmp(argv[1],"--cleanup") && strcmp(argv[1],"--rx-observe") && strcmp(argv[1],"--rx-management") && strcmp(argv[1],"--separate") && strcmp(argv[1],"--separate-rx") && strcmp(argv[1],"--station") && strcmp(argv[1],"--queue") && strcmp(argv[1],"--management-tx") && strcmp(argv[1],"--shared-native-long") && strcmp(argv[1],"--shared-native") && strcmp(argv[1],"--shared-data") && strcmp(argv[1],"--p2p-probe") && strcmp(argv[1],"--p2p-probe-149") && strcmp(argv[1],"--p2p-control-session") && strcmp(argv[1],"--control-session"))) {
            fprintf(stderr,"usage: listener-context-trial --status|--run|--cleanup|--rx-observe|--rx-management|--separate|--separate-rx|--station|--queue|--management-tx|--control-session|--p2p-control-session|--p2p-probe|--p2p-probe-149|--shared-data|--shared-native|--shared-native-long|--system-receive|--system-receive-149\n");return 2;
        }
        const BOOL systemStatus=!strcmp(argv[1],"--system-status");
        const BOOL run=!systemStatus && strcmp(argv[1],"--status")!=0;
        if(run && geteuid()!=0){fprintf(stderr,"administrator required\n");return 2;}
        io_iterator_t iterator=0;io_service_t service=0,other=0;
        kern_return_t kr=IOServiceGetMatchingServices(kIOMasterPortDefault,IOServiceMatching("AirportItlwm"),&iterator);
        if(kr!=KERN_SUCCESS || !(service=IOIteratorNext(iterator))){fprintf(stderr,"AirportItlwm not found\n");if(iterator)IOObjectRelease(iterator);return 3;}
        other=IOIteratorNext(iterator);IOObjectRelease(iterator);
        if(other){IOObjectRelease(other);IOObjectRelease(service);fprintf(stderr,"multiple controllers; refusing\n");return 3;}
        if(systemStatus){
            NSDictionary *native=readProperty(service,CFSTR("AWDLSharedNativeDiscovery"));
            NSDictionary *state=readProperty(service,CFSTR("AWDLListenerContextTrial"));
            NSDictionary *rx=readProperty(service,CFSTR("AWDLRxProbe"));
            NSDictionary *r=rx[@"CoexistenceResources"];
            BOOL qualified=[state[@"SeparateQualified"] boolValue] && r[@"Generation"] &&
                [state[@"QualifiedGeneration"] isEqual:r[@"Generation"]] && r[@"DmaEpochLow"] && r[@"DmaEpochHigh"] &&
                [state[@"QualifiedDma"] unsignedLongLongValue]==(([r[@"DmaEpochHigh"] unsignedLongLongValue]<<32)|[r[@"DmaEpochLow"] unsignedLongLongValue]);
            printf("{\"active\":%d,\"managed\":%d,\"epoch\":%llu,\"qualified\":%d}\n",
                [native[@"Active"] boolValue],[native[@"SystemManaged"] boolValue],[native[@"Epoch"] unsignedLongLongValue],qualified);
            IOObjectRelease(service);return 0;
        }
        id before=readProperty(service,CFSTR("AWDLListenerContextTrial"));
        if(run) {
            const unsigned action=!strcmp(argv[1],"--system-receive-149")?18:!strcmp(argv[1],"--p2p-probe-149")?17:!strcmp(argv[1],"--system-receive")?16:!strcmp(argv[1],"--shared-native-long")?15:!strcmp(argv[1],"--shared-native")?14:!strcmp(argv[1],"--shared-data")?13:!strcmp(argv[1],"--p2p-probe")?12:!strcmp(argv[1],"--p2p-control-session")?11:!strcmp(argv[1],"--control-session")?10:!strcmp(argv[1],"--cleanup")?2:!strcmp(argv[1],"--rx-observe")?3:!strcmp(argv[1],"--rx-management")?4:!strcmp(argv[1],"--separate")?5:!strcmp(argv[1],"--separate-rx")?6:!strcmp(argv[1],"--station")?7:!strcmp(argv[1],"--queue")?8:!strcmp(argv[1],"--management-tx")?9:1;
            NSDictionary *request=@{@"AWDLListenerContextTrial":@(action)};
            kr=IORegistryEntrySetCFProperties(service,(__bridge CFTypeRef)request);
        }
        id after=readProperty(service,CFSTR("AWDLListenerContextTrial"));
        id submission=readProperty(service,CFSTR("AWDLListenerManagementSubmission"));
        id probes=readProperty(service,CFSTR("AWDLRxProbe"));
        id native=readProperty(service,CFSTR("AWDLSharedNativeDiscovery"));
        id discovery=readProperty(service,CFSTR("AWDLNativeDiscovery"));IOObjectRelease(service);
        NSDictionary *out=@{@"shared_native":jsonValue(native),@"discovery":jsonValue(discovery),@"schema":@1,@"operation":[NSString stringWithUTF8String:argv[1]],
            @"submission":jsonValue(submission),@"ior_return":@(kr),@"before":jsonValue(before),@"after":jsonValue(after),
            @"resources":jsonValue([probes isKindOfClass:[NSDictionary class]]?probes[@"CoexistenceResources"]:nil)};
        NSError *error=nil;NSData *data=[NSJSONSerialization dataWithJSONObject:out options:NSJSONWritingPrettyPrinted|NSJSONWritingSortedKeys error:&error];
        if(!data){fprintf(stderr,"JSON failed\n");return 4;}fwrite(data.bytes,1,data.length,stdout);fputc('\n',stdout);
        return kr==KERN_SUCCESS?0:1;
    }
}
