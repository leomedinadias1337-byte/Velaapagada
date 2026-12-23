#include "platform_threads.h"
#include "engine/engine.h"
#include <xenon_soc/xenon_power.h>
#include <ppc/timebase.h>

#define WORKER_STACK 0x10000
static unsigned char stacks[RENDER_STRIPES][WORKER_STACK] __attribute__((aligned(128)));
static volatile RenderJob job;
static volatile unsigned int generation;
static volatile unsigned int done[RENDER_STRIPES];
static bool parallel_ok;

static inline void barrier(void) { __sync_synchronize(); }

static void worker(int k) {
    unsigned int seen=0;
    for(;;) {
        while(generation==seen) __asm__ volatile("or 1,1,1"); /* prioridade baixa */
        __asm__ volatile("or 2,2,2");
        barrier();
        seen=generation;
        job(k);
        barrier();
        done[k]=seen;
    }
}
static void w1(void){worker(1);}
static void w2(void){worker(2);}
static void w3(void){worker(3);}
static void w4(void){worker(4);}
static void w5(void){worker(5);}

static void run_parallel(RenderJob j) {
    if(!parallel_ok) { for(int k=0;k<RENDER_STRIPES;k++) j(k); return; }
    job=j;
    barrier();
    unsigned int g=++generation;
    barrier();
    j(0);
    uint64_t start=mftb();
    for(int k=1;k<RENDER_STRIPES;k++) {
        while(done[k]!=g) {
            if(tb_diff_msec(mftb(),start)>500) {
                /* algum thread nao respondeu: volta a usar um so */
                parallel_ok=false;
                for(int i=k;i<RENDER_STRIPES;i++) if(done[i]!=g) j(i);
                return;
            }
        }
    }
    barrier();
}

void threads_start(void) {
    static void (*const entry[RENDER_STRIPES])(void)={0,w1,w2,w3,w4,w5};
    xenon_thread_startup();
    parallel_ok=true;
    for(int k=1;k<RENDER_STRIPES;k++) {
        barrier();
        if(xenon_run_thread_task(k,stacks[k]+WORKER_STACK-0x100,(void*)entry[k])!=0) parallel_ok=false;
    }
    renderer_parallel=run_parallel;
}
