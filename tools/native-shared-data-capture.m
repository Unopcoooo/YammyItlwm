// Derived from the verified C15/C20 bounded capture workflow; only BPF adds plain/QoS data.
#import <Foundation/Foundation.h>
#import <CoreWLAN/CoreWLAN.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <spawn.h>
#include <fcntl.h>
#include <mach/mach_time.h>
extern char **environ;
static int airportPower(const char *state){
 char *args[]={"/usr/sbin/networksetup","-setairportpower","en0",(char*)state,NULL};
 pid_t pid;int status=0,err=posix_spawn(&pid,args[0],NULL,NULL,args,environ);
 if(err)return err;
 if(waitpid(pid,&status,0)!=pid)return -1;
 return WIFEXITED(status)?WEXITSTATUS(status):-1;
}
static BOOL hasAddress(void){
 FILE *p=popen("/usr/sbin/ipconfig getifaddr en0", "r");if(!p)return NO;
 char address[64];BOOL found=fgets(address,sizeof(address),p)!=NULL;
 return pclose(p)==0&&found;
}
static volatile sig_atomic_t stop=0;
static void interrupted(int s){(void)s;stop=1;}
int main(int argc,char **argv){@autoreleasepool{
 CWInterface *i=[[CWWiFiClient sharedWiFiClient] interfaceWithName:@"en0"];
 CWChannel *target=nil;for(CWChannel *c in i.supportedWLANChannels)if(c.channelNumber==6&&c.channelWidth==kCWChannelWidth20MHz)target=c;
 printf("interface=%s current=%lu width=%ld target6=%d\n",i.interfaceName.UTF8String,(unsigned long)i.wlanChannel.channelNumber,(long)i.wlanChannel.channelWidth,target!=nil);fflush(stdout);
 if(argc==1)return target?0:1;
 if(argc!=2||getuid()!=0||!target)return 2;
 NSString *dir=[NSString stringWithUTF8String:argv[1]];NSError *err=nil;
 if(![[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:NO attributes:nil error:&err]){fprintf(stderr,"output directory: %s\n",err.description.UTF8String);return 3;}
 signal(SIGHUP,SIG_IGN);signal(SIGTERM,interrupted);signal(SIGINT,interrupted);
 CWChannel *old=i.wlanChannel;
 printf("capture_start_pending=1\n");fflush(stdout);sleep(3);
 [i disassociate];BOOL set=[i setWLANChannel:target error:&err];
 printf("set_channel=%d error=%s actual=%lu\n",set,err.description.UTF8String,(unsigned long)i.wlanChannel.channelNumber);fflush(stdout);
 int result=4;pid_t child=-1;NSString *readyUTC=nil,*stopUTC=nil;
 NSISO8601DateFormatter *format=[NSISO8601DateFormatter new];
 format.formatOptions=NSISO8601DateFormatWithInternetDateTime|NSISO8601DateFormatWithFractionalSeconds;
 uint64_t readyTick=0,stopTick=0;int stderrPipe[2]={-1,-1};
 if(pipe(stderrPipe)!=0)set=NO;
 if(stderrPipe[0]>=0)fcntl(stderrPipe[0],F_SETFL,O_NONBLOCK);
 NSMutableData *errorText=[NSMutableData data];
 if(set&&i.wlanChannel.channelNumber==6){
  NSString *file=[dir stringByAppendingPathComponent:@"capture.pcap"];
  child=fork();if(child==0){close(stderrPipe[0]);dup2(stderrPipe[1],STDERR_FILENO);close(stderrPipe[1]);execl("/usr/sbin/tcpdump","tcpdump","-U","-I","-i","en0","-y","IEEE802_11_RADIO","-s","2048","-w",file.fileSystemRepresentation,"(wlan[0] & 0xfc = 0xd0) or (wlan[0] & 0xfc = 0x08) or (wlan[0] & 0xfc = 0x88)",(char*)NULL);_exit(127);}
  if(child>0){close(stderrPipe[1]);stderrPipe[1]=-1;int status=0;BOOL ended=NO;
   for(unsigned n=0;n<20&&!stop;++n){
    char chunk[4096];ssize_t count;
    while((count=read(stderrPipe[0],chunk,sizeof(chunk)))>0){fwrite(chunk,1,count,stderr);[errorText appendBytes:chunk length:(NSUInteger)count];}
    if(!readyUTC){NSString *text=[[NSString alloc] initWithData:errorText encoding:NSUTF8StringEncoding];
     if([text containsString:@"tcpdump: listening on"]){readyUTC=[format stringFromDate:[NSDate date]];readyTick=mach_absolute_time();}}
    if(waitpid(child,&status,WNOHANG)==child){ended=YES;break;}sleep(1);}
   if(!ended){stopUTC=[format stringFromDate:[NSDate date]];stopTick=mach_absolute_time();kill(child,SIGINT);for(unsigned n=0;n<5;++n){if(waitpid(child,&status,WNOHANG)==child){ended=YES;break;}sleep(1);}if(!ended){kill(child,SIGKILL);waitpid(child,&status,0);}}
   result=WIFEXITED(status)?WEXITSTATUS(status):5;
  }
 }
 if(stderrPipe[0]>=0){char chunk[4096];ssize_t count;while((count=read(stderrPipe[0],chunk,sizeof(chunk)))>0)fwrite(chunk,1,count,stderr);close(stderrPipe[0]);}
 if(stderrPipe[1]>=0)close(stderrPipe[1]);
 if(readyUTC&&stopUTC){NSDictionary *window=@{@"ready_utc":readyUTC,@"stop_utc":stopUTC,@"ready_mach_ticks":@(readyTick),@"stop_mach_ticks":@(stopTick),@"clock_bounds_cover_capture":@NO};
  NSData *data=[NSJSONSerialization dataWithJSONObject:window options:NSJSONWritingPrettyPrinted error:nil];
  [data writeToFile:[dir stringByAppendingPathComponent:@"window.native.json"] atomically:YES];}
 if(old)[i setWLANChannel:old error:nil];
 int off=airportPower("off");sleep(2);int on=airportPower("on");
 BOOL restored=NO;
 for(unsigned n=0;n<30;++n){if(hasAddress()){restored=YES;break;}sleep(1);}
 printf("capture_exit=%d power_off_exit=%d power_on_exit=%d restored_ipv4=%d\n",result,off,on,restored);fflush(stdout);
 // Capture success and network recovery are separate evidence.
 return result?result:restored?0:6;
}}
