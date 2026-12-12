#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <X11/Xlib.h>
static Display *display;
static Window window;
static void *nwindowGetDefault(void) {return NULL;}
static bool appletMainLoop(void) {return true;}
static uint64_t armGetSystemTick(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
#define armTicksToNs(x) (x)
static WGPUSurface probeCreateSurface(WGPUInstance instance,void *unused) {
    WGPUSurfaceSourceXlibWindow x=WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
    x.display=display;
    x.window=window;
    WGPUSurfaceDescriptor desc=WGPU_SURFACE_DESCRIPTOR_INIT;
    desc.nextInChain=&x.chain;
    return wgpuInstanceCreateSurface(instance,&desc);
}
static bool run(void);
int main(void) {
    display=XOpenDisplay(NULL);
    if(!display) return 2;
    window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,1280,720,0,0,0);
    XMapWindow(display,window);
    XSync(display,False);
    bool ok=run();
    XDestroyWindow(display,window);
    XCloseDisplay(display);
    return ok?0:1;
}
