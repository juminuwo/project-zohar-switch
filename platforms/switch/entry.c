#ifdef __SWITCH__
#include <switch.h>
#endif
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
static bool net;
extern void NX_NORETURN __libnx_exit(int rc);
extern void __real___nx_win_exit(void);
u32 __nx_nv_transfermem_size=16u<<20;
#ifndef ZOHAR_PLAY
#include "telemetry.h"
#endif
static void logline(const char *fmt,...) {
    char line[384];
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(line,sizeof line,fmt,ap);
    va_end(ap);
#ifndef ZOHAR_PLAY
    transmit(line);
    transmit("\n");
#endif
}

#ifdef __SWITCH__
// Rust's local-exec TLS uses TPIDR_EL0. libnx maintains the same pointer in
// ThreadVars. See bevy-horizon/crates/bevy_horizon/src/compat.rs.
static void set_tls(void) {
    uintptr_t tp;
    __asm__ volatile("mrs %0,tpidrro_el0\nldr %0,[%0,#0x1f8]\nmsr tpidr_el0,%0"
                     : "=r"(tp)::"memory");
}
void userAppInit(void) {set_tls();}
typedef struct {ThreadFunc fn; void *arg;} Entry;
static void enter_thread(void *p) {
    set_tls();
    Entry e=*(Entry*)p;
    free(p);
    e.fn(e.arg);
}
extern Result __real_threadCreate(Thread*,ThreadFunc,void*,void*,size_t,int,int);
Result __wrap_threadCreate(Thread *t,ThreadFunc fn,void *arg,void *stack,size_t size,int prio,int cpu) {
    Entry *p=malloc(sizeof *p);
    if(!p) return MAKERESULT(Module_Libnx,LibnxError_OutOfMemory);
    *p=(Entry){fn,arg};
    Result r=__real_threadCreate(t,enter_thread,p,stack,size,prio,cpu);
    if(R_FAILED(r)) free(p);
    return r;
}
void __wrap___nx_win_exit(void) {
    __real___nx_win_exit();
    logline("Native window closed");
#ifndef ZOHAR_PLAY
    stop_output();
    if(net) socketExit();
#endif
}
#endif
void *zohar_switch_window(void) {return nwindowGetDefault();}
extern int zohar_switch_main(int,char **);
#ifdef ZOHAR_CHECK_SAVE
#include "check-save.h"
#endif
static void run_session(void *p) {
#ifdef ZOHAR_CHECK_SAVE
    check_save();
    check_disc(1);
    check_disc(2);
#endif
    char **args=p;
    int count=0;
    while (args[count]) count++;
    int rc=zohar_switch_main(count,args);
    logline("Episode II session returned %d",rc);
}
int main(void) {
#ifndef ZOHAR_PLAY
    net=R_SUCCEEDED(socketInitializeDefault());
    if(!net || !start_output()) __libnx_exit(0);
#endif
    u64 total=0;
    svcGetInfo(&total,InfoType_TotalMemorySize,CUR_PROCESS_HANDLE,0);
#ifndef ZOHAR_PLAY
    extern char *fake_heap_start, *fake_heap_end;
    logline("Image %p heap %p to %p",_start,fake_heap_start,fake_heap_end);
#endif
    logline("Zohar x2 hardware test, process memory %llu MiB",total>>20);
    if(total<(1024ULL<<20)) __libnx_exit(0);
    if (R_FAILED(romfsInit())) {logline("RomFS mount failed"); __libnx_exit(0);}
#ifdef ZOHAR_SD
    const char *pack="sdmc:/switch/zohar-test/packs/main.zpk";
    logline("Starting Episode II from verified SD packs");
#else
    const char *pack="romfs:/main.zpk";
    logline("Starting Episode II from test data");
#endif
    char *args[]={"zohar","--game","x2","--data-dir","sdmc:/switch/zohar-test/", "--pack",(char*)pack,
        "--backend","vulkan","--resolution",
#ifdef ZOHAR_720P
        "720p",
#elif defined(ZOHAR_480P)
        "480p",
#else
        "original",
#endif
#ifndef ZOHAR_PLAY
        "--stats-every","2",
#endif
        "--set","video.vertex_stage=very_fast",
#if defined(ZOHAR_PLAY)
        // Interactive, with no frame limit.
#elif defined(ZOHAR_START)
        "--replay","romfs:/new-game.zrec","--replay-every-frame","--frames","1800",
#elif defined(ZOHAR_BATTLE)
        "--no-input","--game-arg","scene=6313","--game-arg","battle=6309,pilot=1,quit=1","--frames","1900",
#elif defined(ZOHAR_FIELD)
        "--game-arg","scene=7001","--frames","2100",
#else
        "--frames","450",
#endif
        NULL};
    Thread worker;
    Result result=threadCreate(&worker,run_session,args,NULL,8u<<20,0x2c,-2);
    if(R_SUCCEEDED(result)) {
        result=threadStart(&worker);
        if(R_SUCCEEDED(result)) result=threadWaitForExit(&worker);
        threadClose(&worker);
    }
    if(R_FAILED(result)) logline("Session thread failed: %x",result);
    romfsExit();
    __libnx_exit(0);
}
