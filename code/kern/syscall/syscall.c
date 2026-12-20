#include <unistd.h>
#include <proc.h>
#include <syscall.h>
#include <trap.h>
#include <stdio.h>
#include <pmm.h>
#include <assert.h>
#include <clock.h>
#include <error.h>
#include <vmm.h>

// lab5 function1 2414029: translate the register ABI to the process interfaces.
static int sys_exit(uint64_t args[])
{
    return do_exit((int)args[0]);
}

static int sys_fork(uint64_t args[])
{
    struct trapframe *tf = current->tf;
    return do_fork(0, tf->gpr.sp, tf);
}

static int sys_wait(uint64_t args[])
{
    return do_wait((int)args[0], (int *)(uintptr_t)args[1]);
}

static int sys_exec(uint64_t args[])
{
    return do_execve((const char *)(uintptr_t)args[0], args[1],
                     (unsigned char *)(uintptr_t)args[2], args[3]);
}

static int sys_yield(uint64_t args[])
{
    return do_yield();
}

static int sys_kill(uint64_t args[])
{
    return do_kill((int)args[0]);
}

static int sys_getpid(uint64_t args[])
{
    return current->pid;
}

static int sys_putc(uint64_t args[])
{
    cputchar((int)args[0]);
    return 0;
}

static int sys_pgdir(uint64_t args[])
{
    struct mm_struct *mm = current->mm;
    if (mm == NULL) {
        return -E_INVAL;
    }

    // Report user virtual addresses and permissions without exposing PPNs.
    list_entry_t *list = &mm->mmap_list;
    lock_mm(mm);
    for (list_entry_t *entry = list_next(list); entry != list;
         entry = list_next(entry)) {
        struct vma_struct *vma = le2vma(entry, list_link);
        for (uintptr_t addr = vma->vm_start; addr < vma->vm_end; addr += PGSIZE) {
            pte_t *pte = get_pte(mm->pgdir, addr, 0);
            if (pte != NULL && (*pte & (PTE_V | PTE_U)) == (PTE_V | PTE_U)) {
                cprintf("  %08lx %c%c%c\n", addr, *pte & PTE_R ? 'r' : '-',
                        *pte & PTE_W ? 'w' : '-', *pte & PTE_X ? 'x' : '-');
            }
        }
    }
    unlock_mm(mm);
    return 0;
}


static int sys_gettime(uint64_t arg[]){
    return (int)ticks*10;
}
static int sys_lab6_set_priority(uint64_t arg[]){
    uint64_t priority = (uint64_t)arg[0];
    lab6_set_priority(priority);
    return 0;
}
// Lab6 Challenge 1: install the hints before returning to user mode.
// In this single-core kernel a syscall runs with local interrupts disabled.
// All challenge policies read the keys at selection, not at insertion.
static int sys_ch1_fork(uint64_t args[]) {
    if (!args[0] || args[0] > 1000000 || !args[1] || args[1] > 65535)
        return -E_INVAL;
    int pid = sys_fork(args);
    if (pid > 0) {
        struct proc_struct *p = find_proc(pid);
        assert(p != NULL && p->parent == current);
        p->ch_hint = (uint32_t)args[0];
        p->lab6_priority = (uint32_t)args[1];
    }
    return pid;
}
static int sys_ch1_ticks(uint64_t args[]) {
    return (int)current->ch_used;
}
static int (*syscalls[])(uint64_t arg[]) = {
    [SYS_ch1_fork] = sys_ch1_fork,
    [SYS_ch1_ticks] = sys_ch1_ticks,
    [SYS_exit]              sys_exit,
    [SYS_fork]              sys_fork,
    [SYS_wait]              sys_wait,
    [SYS_exec]              sys_exec,
    [SYS_yield]             sys_yield,
    [SYS_kill]              sys_kill,
    [SYS_getpid]            sys_getpid,
    [SYS_putc]              sys_putc,
    [SYS_pgdir]             sys_pgdir,
    [SYS_gettime]           sys_gettime,
    [SYS_lab6_set_priority]  sys_lab6_set_priority,
};

#define NUM_SYSCALLS        ((sizeof(syscalls)) / (sizeof(syscalls[0])))




void syscall(void)
{
    struct trapframe *tf = current->tf;
    uintptr_t number = tf->gpr.a0;
    int ret = -E_INVAL;

    if (number < NUM_SYSCALLS && syscalls[number] != NULL) {
        uint64_t args[] = {tf->gpr.a1, tf->gpr.a2, tf->gpr.a3,
                           tf->gpr.a4, tf->gpr.a5};
        ret = syscalls[number](args);
    }
    tf->gpr.a0 = ret;
}
