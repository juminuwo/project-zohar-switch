#include "stage-network.h"
// Single-use receiver for the four locally converted packs. No remote paths or commands.
#include <switch.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#define ROOT "sdmc:/switch/zohar-test/packs/"
struct Pack {const char *name; u64 size; unsigned char hash[32];};
#include "packs.h"
_Static_assert(sizeof(off_t)>=8,"large files required");
static unsigned char buf[512*1024] __attribute__((aligned(4096)));
static int peer=-1;
static bool announce(const char *msg, int i, u64 n) {
    char line[128];
    int len=snprintf(line,sizeof line,"%s %d %llu\n",msg,i,(unsigned long long)n);
    printf("%s",line);
    consoleUpdate(NULL);
    return send(peer,line,len,0)==len;
}
static bool verify(int i,const char *path) {
    int f=open(path,O_RDONLY);
    if(f<0) return false;
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    u64 pos=0;
    while(pos<packs[i].size && appletMainLoop()) {
        ssize_t got=read(f,buf,sizeof buf);
        if(got<1) break;
        sha256ContextUpdate(&ctx,buf,got);
        pos+=got;
    }
    close(f);
    unsigned char digest[32];
    sha256ContextGetHash(&ctx,digest);
    return pos==packs[i].size && !memcmp(digest,packs[i].hash,32);
}
static bool receive_pack(int i) {
    char path[160],part[180];
    snprintf(path,sizeof path,ROOT "%s",packs[i].name);
    snprintf(part,sizeof part,"%s.part",path);
    struct stat s;
    if(!stat(path,&s)) return s.st_size==packs[i].size && verify(i,path);
    if(errno!=ENOENT) return false;
    u64 pos=0;
    if(!stat(part,&s)) pos=s.st_size;
    else if(errno!=ENOENT) return false;
    if(pos>packs[i].size) return false;
    struct statvfs v;
    if(statvfs(ROOT,&v) || (u64)v.f_bavail*v.f_frsize < packs[i].size-pos+(512ULL<<20)) return false;
    int f=open(part,O_WRONLY|O_CREAT|O_APPEND,0600);
    if(f<0) return false;
    bool ok=announce("GET",i,pos);
    while(ok && pos<packs[i].size && appletMainLoop()) {
        size_t want=packs[i].size-pos;
        if(want>sizeof buf) want=sizeof buf;
        size_t n=0;
        while(n<want) {
            ssize_t got=recv(peer,buf+n,want-n,0);
            if(got<1){ok=false;break;}
            n+=got;
        }
        if(!ok || write(f,buf,n)!=(ssize_t)n) {ok=false;break;}
        pos+=n;
        if((pos>>26)!=((pos-n)>>26)) ok=announce("PROGRESS",i,pos);
    }
    if(close(f) || !ok || pos!=packs[i].size) return false;
    if(!announce("VERIFY",i,pos) || !verify(i,part)) return false;
    return stat(path,&s)<0 && errno==ENOENT && !rename(part,path);
}
static bool stage(void) {
    int server=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(28772),.sin_addr.s_addr=inet_addr(SWITCH_IP)};
    int one=1;
    setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    if(bind(server,(struct sockaddr*)&addr,sizeof addr)||listen(server,1)) return false;
    struct pollfd p={server,POLLIN,0};
    if(poll(&p,1,30000)<=0) return false;
    socklen_t len=sizeof addr;
    peer=accept(server,(struct sockaddr*)&addr,&len);
    close(server);
    if(peer<0 || addr.sin_addr.s_addr!=inet_addr(HOST_IP)) return false;
    struct timeval tv={30,0};
    setsockopt(peer,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    char token[32];
    if(recv(peer,token,sizeof token,MSG_WAITALL)!=sizeof token || memcmp(token,key,32)) return false;
    if(send(peer,reply,32,0)!=32) return false;
    if(mkdir(ROOT,0700)&&errno!=EEXIST) return false;
    for(int i=0;i<4;i++)
        if(!receive_pack(i) || !announce("OK",i,packs[i].size)) return false;
    return true;
}
int main(void) {
    consoleInit(NULL);
    printf("Episode II local pack transfer\n");
    consoleUpdate(NULL);
    if(R_SUCCEEDED(socketInitializeDefault())) {
        if(!stage()) {announce("FAILED",errno,0);svcSleepThread(3000000000ULL);}
        if(peer>=0) close(peer);
        socketExit();
    }
    consoleExit(NULL);
    return 0;
}
