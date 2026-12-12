#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

static char lines[24][128];
static int used;

static void add(const char *line) {
    if (used >= 24) return;
    while (isspace((unsigned char)*line)) ++line;
    size_t n=0;
    for (; *line && n<sizeof(lines[0])-1; ++line) {
        if (isspace((unsigned char)*line)) {
            if (n && lines[used][n-1]!=' ') lines[used][n++]=' ';
        } else if (isprint((unsigned char)*line)) lines[used][n++]=*line;
    }
    if (n) ++used;
}

static void collect(void) {
    FILE *f=fopen("sdmc:/gpu-probe.log","r");
    char line[512];
    if (f) {
        while (fgets(line,sizeof line,f)) {
            if (strstr(line,"GPU probe 0.")) { used=0; memset(lines,0,sizeof lines); }
            if (used==13) {
                memmove(lines[1],lines[2],11*sizeof lines[0]);
                memset(lines[12],0,sizeof lines[12]);
                used--;
            }
            add(line);
        }
        fclose(f);
        if (!used) add("Empty GPU probe log");
    } else add("No GPU probe log");
    const char *root="sdmc:/atmosphere/crash_reports";
    DIR *d=opendir(root);
    if (!d) { add("No crash report directory"); return; }
    struct dirent *e;
    char name[96]={0},path[160];
    while ((e=readdir(d))) {
        size_t n=strlen(e->d_name);
        if (n>4 && n<sizeof name && !strcmp(e->d_name+n-4,".log") && strcmp(e->d_name,name)>0)
            memcpy(name,e->d_name,n+1);
    }
    closedir(d);
    if (!*name) { add("No crash reports"); return; }
    snprintf(path,sizeof path,"%s/%s",root,name);
    f=fopen(path,"r");
    if (!f) { add("Cannot read latest report"); return; }
    int matches=0;
    while (fgets(line,sizeof line,f)) {
        char *p=strstr(line,"Module Id:");
        if (!p) continue;
        char id[17]={0};
        int i=0;
        for (p+=10;*p && i<16;p++) if (isxdigit((unsigned char)*p)) id[i++]=tolower((unsigned char)*p);
        if (!strcmp(id,"6b853725f1374535")) {matches=1;break;}
        if (!strcmp(id,"025c0a5270ed8ed1")) {matches=2;break;}
        if (!strcmp(id,"434782f48cdb878d")) {matches=3;break;}
        if (!strcmp(id,"52591a3461b831bf")) {matches=4;break;}
        if (!strcmp(id,"4eb77c849c5500bd")) {matches=5;break;}
    }
    if (matches) {
        add(matches==5 ? "Matched GPU probe 0.5 crash" : matches==4 ? "Matched GPU probe 0.4 crash" : matches==3 ? "Matched GPU probe 0.3 crash" : matches==2 ? "Matched GPU probe 0.2 crash" : "Matched GPU probe 0.1 crash");
        rewind(f);
        while (fgets(line,sizeof line,f)) {
            if (strstr(line,"Module Info:") || strstr(line,"Thread Report:")) break;
            if (strstr(line,"Result:") || strstr(line,"    Type:") || strstr(line,"    Address:") ||
                strstr(line,"Fault Address:") || strstr(line," PC:") || strstr(line," LR:") ||
                strstr(line,"ReturnAddress[")) add(line);
        }
    } else add("Latest report has no matching probe build ID");
    fclose(f);
}

int main(void) {
#ifdef __SWITCH__
    consoleInit(NULL);
    printf("GPU probe recovery - reading logs\n");
    consoleUpdate(NULL);
#endif
    collect();
    for (int i=0;i<used;i++) puts(lines[i]);
#ifdef __SWITCH__
    consoleUpdate(NULL);
    bool net=R_SUCCEEDED(socketInitializeDefault());
    int fd=net ? nxlinkStdioForDebug() : -1;
    if (fd>=0) {
        for (int i=0;i<used;i++) fprintf(stderr,"%s\n",lines[i]);
        fflush(stderr);
        close(fd);
    }
    if (net) socketExit();
    printf("\n%s  Press + to exit.\n",fd>=0?"Sent to workstation.":"No log connection. Please take a photo.");
    consoleUpdate(NULL);
    PadState pad;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad)&HidNpadButton_Plus) break;
        svcSleepThread(16000000);
    }
    consoleExit(NULL);
#endif
    return 0;
}
