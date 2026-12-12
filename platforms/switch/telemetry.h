#include "diagnostic-network.h"
// For local hardware diagnostics only. No command or file access.
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <string.h>
#include "zohar/zlog.h"

static int output=-1, sink=-1;
static void transmit(const char *msg) {
    if(output<0) return;
    size_t n=strlen(msg);
    while(n) {
        ssize_t sent=send(output,msg,n,0);
        if(sent<=0) { close(output); output=-1; return; }
        n-=sent;
        msg+=sent;
    }
}
static void report(void *user,int channel,int level,const char *text) {
    (void)user;
    static const char *names[]={"trace","debug","info","warn","error","off"};
    char header[128];
    snprintf(header,sizeof header,"[%s] %s: ",names[level],zlog_channel_name(channel));
    transmit(header);
    transmit(text);
    transmit("\n");
}
static bool start_output(void) {
    int server=socket(AF_INET,SOCK_STREAM,0);
    if(server<0) return false;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(28773),.sin_addr.s_addr=inet_addr(SWITCH_IP)};
    int one=1;
    setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct pollfd ready={.fd=server,.events=POLLIN};
    if(!bind(server,(struct sockaddr*)&addr,sizeof addr) && !listen(server,1) && poll(&ready,1,12000)>0) {
        socklen_t len=sizeof addr;
        int client=accept(server,(struct sockaddr*)&addr,&len);
        if(client>=0) {
            if(addr.sin_addr.s_addr!=inet_addr(HOST_IP)) close(client);
            else output=client;
        }
    }
    close(server);
    if(output<0) return false;
    struct timeval tv={1,0};
    setsockopt(output,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    sink=zlog_add_sink(report,NULL);
    return true;
}
static void stop_output(void) {
    if(sink>=0) zlog_remove_sink(sink);
    if(output>=0) close(output);
}

// Attach crash offsets to the matching local ELF without dumping game memory.
extern const char _start[];
unsigned char __nx_exception_stack[0x10000] __attribute__((aligned(16)));
u64 __nx_exception_stack_size=sizeof __nx_exception_stack;
void __libnx_exception_handler(ThreadExceptionDump *ctx) {
    char msg[192];
    u64 base=(uintptr_t)_start;
    snprintf(msg,sizeof msg,"exception %u pc=%llx lr=%llx far=%llx esr=%x\n",
             ctx->error_desc,ctx->pc.x-base,ctx->lr.x-base,ctx->far.x,ctx->esr);
    transmit(msg);
    MemoryInfo region={0};
    u32 page=0;
    svcQueryMemory(&region,&page,ctx->far.x);
    snprintf(msg,sizeof msg,"region=%llx len=%llx perm=%x type=%x x22=%llx x28=%llx sp=%llx\n",
             region.addr,region.size,region.perm,region.type,ctx->cpu_gprs[22].x,ctx->cpu_gprs[28].x,ctx->sp.x);
    transmit(msg);
}
