#include "zohar/zsv.h"
#include <sys/stat.h>
// Exercise the filesystem used by real saves, confined to a new test directory.
static void check_save(void) {
    char path[128];
    snprintf(path,sizeof path,"sdmc:/switch/zohar-test/check-%llx",(unsigned long long)armGetSystemTick());
    if(mkdir(path,0700)) {logline("Save test cannot create its directory");return;}
    ZsvStore *store=zsv_store_open(path,"x2","SLPS-25368",1);
    if(!store) {logline("Save test cannot open store");rmdir(path);return;}
    static unsigned char sample[65536],copy[65536];
    for(int i=1;i<=3;i++) {
        memset(sample,i,sizeof sample);
        int write_rc=zsv_slot_write(store,0,sample,sizeof sample);
        int read_rc=zsv_slot_read(store,0,copy,sizeof copy);
        int same=!memcmp(sample,copy,sizeof sample);
        logline("Save test %d write=%d read=%d identical=%d",i,write_rc,read_rc,same);
        if(write_rc || read_rc || !same) break;
    }
    zsv_slot_delete(store,0);
    zsv_store_close(store);
    rmdir(path);
}

#include "zohar/zfs.h"
static void check_disc(int disc) {
    char path[128];
    snprintf(path,sizeof path,"sdmc:/switch/zohar-test/packs/disc%d.zpk",disc);
    int rc=0;
    ZpkPack *zpk=zpk_open(path,&rc);
    if(!zpk) {logline("Disc %d open failed %d",disc,rc);return;}
    unsigned char sample[512];
    int tested=0,failed=0;
    for(uint64_t i=0;i<zpk_entry_count(zpk);i++) {
        ZpkEntryInfo entry;
        if(zpk_entry_info(zpk,i,&entry)!=Z_OK) {failed++;continue;}
        if(entry.size<sizeof sample || !strstr(entry.key,".sfd")) continue;
        tested++;
        if(zpk_read(zpk,i,0,sample,sizeof sample)!=Z_OK ||
           zpk_read(zpk,i,entry.size-sizeof sample,sample,sizeof sample)!=Z_OK)
            failed++;
    }
    logline("Disc %d movie boundary reads: %d entries, %d failures",disc,tested,failed);
    zpk_close(zpk);
}
