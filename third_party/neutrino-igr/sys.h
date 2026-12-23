/*
  sys.h - what igr.c, menu.c and ra.c need of the console's kernel and Neutrino's own small SDK (ee/mini) does not
  have. Called as in ps2sdk.
*/

#ifndef SYS_H
#define SYS_H

#include <kernel.h>
#include <sifdma.h>

enum { INTC_SBUS = 1, INTC_VBLANK_E = 3 };

typedef struct
{
    int status;
    void *func;
    void *stack;
    int stack_size;
    void *gp_reg;
    int initial_priority;
    int current_priority;
    u32 attr;
    u32 option;
} ee_thread_t;

void ResetEE(u32 init_bitfield);
void iResetEE(u32 init_bitfield);
void Exit(int code);
int AddIntcHandler(int cause, int (*handler)(int cause), int next);
int EnableIntc(int cause);
int iDisableIntc(int cause);
int iDisableDmac(int channel);
int CreateThread(ee_thread_t *thread);
int StartThread(int id, void *args);
int ChangeThreadPriority(int id, int priority);
int iChangeThreadPriority(int id, int priority);
int iWakeupThread(int id);
int SuspendThread(int id);
int iSuspendThread(int id);
int ResumeThread(int id);
int iSifDmaStat(u32 id);
void InitTLB(void);

#define ExitHandler() __asm__ volatile("sync\n\tei")

#endif
