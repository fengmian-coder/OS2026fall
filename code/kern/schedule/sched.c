#include <list.h>
#include <sync.h>
#include <proc.h>
#include <sched.h>
#include <stdio.h>
#include <assert.h>
#include <default_sched.h>
#include <challenge.h>
#ifndef CH1_POLICY
#define CH1_POLICY default_sched_class
#endif

// the list of timer
static list_entry_t timer_list;

static struct sched_class *sched_class;

static struct run_queue *rq;

static inline void
sched_class_enqueue(struct proc_struct *proc)
{
    if (proc != idleproc)
    {
        sched_class->enqueue(rq, proc);
    }
}

static inline void
sched_class_dequeue(struct proc_struct *proc)
{
    sched_class->dequeue(rq, proc);
}

static inline struct proc_struct *
sched_class_pick_next(void)
{
    return sched_class->pick_next(rq);
}

void sched_class_proc_tick(struct proc_struct *proc)
{
    if (proc != idleproc)
    {
        if (proc->ch_used != 0xffffffffU) proc->ch_used++;
        sched_class->proc_tick(rq, proc);
    }
    else
    {
        proc->need_resched = 1;
    }
}

static struct run_queue __rq;

void sched_init(void)
{
    list_init(&timer_list);

    sched_class = &CH1_POLICY;

    rq = &__rq;
    rq->max_time_slice = MAX_TIME_SLICE;
    sched_class->init(rq);

    cprintf("sched class: %s\n", sched_class->name);
}

void wakeup_proc(struct proc_struct *proc)
{
    assert(proc->state != PROC_ZOMBIE);
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        if (proc->state != PROC_RUNNABLE)
        {
            proc->state = PROC_RUNNABLE;
            proc->wait_state = 0;
            if (proc != current)
            {
                sched_class_enqueue(proc);
            }
        }
        else
        {
            warn("wakeup runnable process.\n");
        }
    }
    local_intr_restore(intr_flag);
}

//lab4 请补充你在lab4中的代码

//lab6 2412074: adapt schedule to the common scheduler framework.
void
schedule(void)
{
    bool intr_flag;
    struct proc_struct *next;

    // Protect scheduler state and run queue operations.
    local_intr_save(intr_flag);
    {
        current->need_resched = 0;

        // Requeue the current process if it remains runnable.
        // The wrapper excludes idleproc from the run queue.
        if (current->state == PROC_RUNNABLE) {
            sched_class_enqueue(current);
        }

        // Select the next process using the active scheduler.
        if ((next = sched_class_pick_next()) != NULL) {
            sched_class_dequeue(next);
        }

        // Fall back to the idle process if no task is runnable.
        if (next == NULL) {
            next = idleproc;
        }

        // Record the scheduling event.
        next->runs++;

        // Switch context only when the selected process changes.
        if (next != current) {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
