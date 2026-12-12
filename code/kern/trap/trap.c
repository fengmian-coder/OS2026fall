#include <defs.h>
#include <mmu.h>
#include <memlayout.h>
#include <clock.h>
#include <trap.h>
#include <riscv.h>
#include <stdio.h>
#include <assert.h>
#include <console.h>
#include <vmm.h>
#include <kdebug.h>
#include <unistd.h>
#include <syscall.h>
#include <error.h>
#include <sched.h>
#include <sync.h>
#include <sbi.h>
#include <proc.h>

#define TICK_NUM 100

static void print_ticks()
{
    cprintf("%d ticks\n", TICK_NUM);
#ifdef DEBUG_GRADE
    cprintf("End of Test.\n");
    panic("EOT: kernel seems ok.");
#endif
}

/* idt_init - initialize IDT to each of the entry points in kern/trap/vectors.S */
void idt_init(void)
{
    extern void __alltraps(void);
    /* Set sscratch register to 0, indicating to exception vector that we are
     * presently executing in the kernel */
    write_csr(sscratch, 0);
    /* Set the exception vector address */
    write_csr(stvec, &__alltraps);
    /* Allow kernel to access user memory */
    set_csr(sstatus, SSTATUS_SUM);
}

/* trap_in_kernel - test if trap happened in kernel */
bool trap_in_kernel(struct trapframe *tf)
{
    return (tf->status & SSTATUS_SPP) != 0;
}

void print_trapframe(struct trapframe *tf)
{
    cprintf("trapframe at %p\n", tf);
    print_regs(&tf->gpr);
    cprintf("  status   0x%08x\n", tf->status);
    cprintf("  epc      0x%08x\n", tf->epc);
    cprintf("  tval 0x%08x\n", tf->tval);
    cprintf("  cause    0x%08x\n", tf->cause);
}

void print_regs(struct pushregs *gpr)
{
    cprintf("  zero     0x%08x\n", gpr->zero);
    cprintf("  ra       0x%08x\n", gpr->ra);
    cprintf("  sp       0x%08x\n", gpr->sp);
    cprintf("  gp       0x%08x\n", gpr->gp);
    cprintf("  tp       0x%08x\n", gpr->tp);
    cprintf("  t0       0x%08x\n", gpr->t0);
    cprintf("  t1       0x%08x\n", gpr->t1);
    cprintf("  t2       0x%08x\n", gpr->t2);
    cprintf("  s0       0x%08x\n", gpr->s0);
    cprintf("  s1       0x%08x\n", gpr->s1);
    cprintf("  a0       0x%08x\n", gpr->a0);
    cprintf("  a1       0x%08x\n", gpr->a1);
    cprintf("  a2       0x%08x\n", gpr->a2);
    cprintf("  a3       0x%08x\n", gpr->a3);
    cprintf("  a4       0x%08x\n", gpr->a4);
    cprintf("  a5       0x%08x\n", gpr->a5);
    cprintf("  a6       0x%08x\n", gpr->a6);
    cprintf("  a7       0x%08x\n", gpr->a7);
    cprintf("  s2       0x%08x\n", gpr->s2);
    cprintf("  s3       0x%08x\n", gpr->s3);
    cprintf("  s4       0x%08x\n", gpr->s4);
    cprintf("  s5       0x%08x\n", gpr->s5);
    cprintf("  s6       0x%08x\n", gpr->s6);
    cprintf("  s7       0x%08x\n", gpr->s7);
    cprintf("  s8       0x%08x\n", gpr->s8);
    cprintf("  s9       0x%08x\n", gpr->s9);
    cprintf("  s10      0x%08x\n", gpr->s10);
    cprintf("  s11      0x%08x\n", gpr->s11);
    cprintf("  t3       0x%08x\n", gpr->t3);
    cprintf("  t4       0x%08x\n", gpr->t4);
    cprintf("  t5       0x%08x\n", gpr->t5);
    cprintf("  t6       0x%08x\n", gpr->t6);
}

extern struct mm_struct *check_mm_struct;

//lab6 function1-2 YOUR CODE update interrupt_handler
void interrupt_handler(struct trapframe *tf) {
    // 去掉 scause 的最高位，得到中断原因编号
    uintptr_t cause = tf->cause & (((uintptr_t)-1) >> 1);

    switch (cause) {
        case IRQ_S_TIMER:
            // Re-arm the timer before returning from the interrupt.
            clock_set_next_event();
            ticks++;

            // Let the idle loop/scheduler know that a reschedule is needed.
            if (current != NULL) {
                current->need_resched = 1;
            }

            if (ticks % TICK_NUM == 0) {
                print_ticks();
            }
            break;

        case IRQ_S_SOFT:
            // 处理Supervisor软件中断
            cprintf("Supervisor software interrupt\n");
            break;


        default:
             // 未知中断：输出原因编号
             cprintf("Unknown interrupt: cause %d\n", (int)cause);

             // 输出完整的TrapFrame用于调试
             print_trapframe(tf);
             break;

    }
}

void kernel_execve_ret(struct trapframe *tf, uintptr_t kstacktop);


void exception_handler(struct trapframe *tf) {
    if (tf->cause == CAUSE_USER_ECALL) {
        // ecall has a fixed 32-bit encoding. fork must copy the advanced PC.
        tf->epc += 4;
        syscall();
        return;
    }

    if (!trap_in_kernel(tf)) {
        if (tf->cause == CAUSE_STORE_PAGE_FAULT && current != NULL) {
            int ret = do_pgfault(current->mm, tf->cause, tf->tval);
            if (ret == 0) {
                // Retry the original store with the new writable mapping.
                return;
            }
            if (ret == -E_NO_MEM) {
                do_exit(ret);
                return;
            }
        }
        cprintf("User exception: cause %lu, epc %08lx, address %08lx\n",
                tf->cause, tf->epc, tf->tval);
        do_exit(-E_KILLED);
        return;
    }

    switch (tf->cause) {


case CAUSE_BREAKPOINT: {
    // 输出断点异常发生的位置
    cprintf("Breakpoint at 0x%08x\n", tf->epc);

    // 读取断点指令的低16位
    uint16_t insn = *(const uint16_t *)(uintptr_t)tf->epc;

    // 根据指令长度更新异常返回地址
    // 压缩指令为2字节，普通指令为4字节
    if ((insn & 0x3) == 0x3) {
        tf->epc += 4;
    } else {
        tf->epc += 2;
    }
    break;
}


    case CAUSE_ILLEGAL_INSTRUCTION: {
    cprintf("Illegal instruction at 0x%08x\n", tf->epc);

    uint16_t insn = *(const uint16_t *)(uintptr_t)tf->epc;

    if ((insn & 0x3) == 0x3) {
        tf->epc += 4;
    } else {
        tf->epc += 2;
    }
    break;
}

    default:
        // 未知异常：输出完整TrapFrame便于调试
        print_trapframe(tf);
        break;
    }
}


static inline void trap_dispatch(struct trapframe *tf)
{
    if ((intptr_t)tf->cause < 0)
    {
        // interrupts
        interrupt_handler(tf);
    }
    else
    {
        // exceptions
        exception_handler(tf);
    }
}

/* *
 * trap - handles or dispatches an exception/interrupt. if and when trap() returns,
 * the code in kern/trap/trapentry.S restores the old CPU state saved in the
 * trapframe and then uses the iret instruction to return from the exception.
 * */
void trap(struct trapframe *tf) {
    if (current == NULL) {
        trap_dispatch(tf);
        return;
    }

    // Keep the live frame visible to syscalls, and preserve it across nesting.
    struct trapframe *previous = current->tf;
    bool from_user = !trap_in_kernel(tf);
    current->tf = tf;
    trap_dispatch(tf);
    current->tf = previous;

    if (from_user) {
        if (current->flags & PF_EXITING) {
            do_exit(-E_KILLED);
        }
        if (current->need_resched) {
            schedule();
        }
        // A process can be killed while descheduled inside this trap.
        if (current->flags & PF_EXITING) {
            do_exit(-E_KILLED);
        }
    }
}
