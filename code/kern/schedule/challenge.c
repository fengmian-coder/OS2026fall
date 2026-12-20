// Lab6 Challenge 1. Ready list order breaks ties, including simultaneous arrivals.
#include <proc.h>
#include <assert.h>
#include <clock.h>
#include <challenge.h>

static void ch_init(struct run_queue *q) {
    list_init(&q->run_list);
    q->proc_num = 0;
    q->lab6_run_pool = NULL;
    if (q->max_time_slice <= 0) q->max_time_slice = MAX_TIME_SLICE;
}

static void ch_enqueue(struct run_queue *q, struct proc_struct *p) {
    assert(!p->rq && list_empty(&p->run_link));
    p->ch_since = ticks;
    list_add_before(&q->run_list, &p->run_link);
    p->rq = q;
    q->proc_num++;
}

static void ch_dequeue(struct run_queue *q, struct proc_struct *p) {
    assert(p->rq == q && q->proc_num && !list_empty(&p->run_link));
    list_del_init(&p->run_link);
    p->rq = NULL;
    q->proc_num--;
}

enum rule { SHORT, RATIO, URGENT, REMAIN };
static uint32_t estimate(struct proc_struct *p) {
    return p->ch_hint ? p->ch_hint : MAX_TIME_SLICE;
}
static uint32_t remaining(struct proc_struct *p) {
    uint32_t len = estimate(p);
    return len > p->ch_used ? len - p->ch_used : 1;
}

static bool better(struct proc_struct *a, struct proc_struct *b, enum rule r) {
    switch (r) {
    case SHORT: return estimate(a) < estimate(b);
    case REMAIN: return remaining(a) < remaining(b);
    case URGENT: return a->lab6_priority > b->lab6_priority;
    case RATIO: {
        // Compare 1 + wait / estimate without floating point. Cap at UINT32_MAX.
        size_t wa = ticks - a->ch_since, wb = ticks - b->ch_since;
        if (wa > 0xffffffffU) wa = 0xffffffffU;
        if (wb > 0xffffffffU) wb = 0xffffffffU;
        return (uint64_t)wa * estimate(b) > (uint64_t)wb * estimate(a);
    }
    }
    return 0;
}
static struct proc_struct *best(struct run_queue *q, enum rule r) {
    struct proc_struct *winner = NULL;
    list_entry_t *head = &q->run_list;
    for (list_entry_t *it = list_next(head); it != head; it = list_next(it)) {
        struct proc_struct *p = le2proc(it, run_link);
        if (!winner || better(p, winner, r)) winner = p;
    }
    return winner;
}
static struct proc_struct *fifo_next(struct run_queue *q) {
    return list_empty(&q->run_list) ? NULL : le2proc(list_next(&q->run_list), run_link);
}
static struct proc_struct *sjf_next(struct run_queue *q) { return best(q, SHORT); }
static struct proc_struct *hrrn_next(struct run_queue *q) { return best(q, RATIO); }
static struct proc_struct *priority_next(struct run_queue *q) { return best(q, URGENT); }
static struct proc_struct *srtf_next(struct run_queue *q) { return best(q, REMAIN); }

// The common tick wrapper accounts for service before calling these hooks.
static void keep_running(struct run_queue *q, struct proc_struct *p) {
    (void)q; (void)p;  // never clear an existing yield/exit request
}
static void srtf_tick(struct run_queue *q, struct proc_struct *p) {
    struct proc_struct *waiter = srtf_next(q);
    if (waiter && better(waiter, p, REMAIN)) p->need_resched = 1;
}
static void priority_tick(struct run_queue *q, struct proc_struct *p) {
    struct proc_struct *waiter = priority_next(q);
    if (waiter && better(waiter, p, URGENT)) p->need_resched = 1;
}

#define POLICY(label, choose, tick) { .name = label, .init = ch_init, .enqueue = ch_enqueue, \
    .dequeue = ch_dequeue, .pick_next = choose, .proc_tick = tick }
struct sched_class fifo_class = POLICY("FIFO", fifo_next, keep_running);
struct sched_class sjf_class = POLICY("SJF", sjf_next, keep_running);
struct sched_class hrrn_class = POLICY("HRRN", hrrn_next, keep_running);
struct sched_class priority_class = POLICY("Priority", priority_next, keep_running);
struct sched_class srtf_class = POLICY("SRTF", srtf_next, srtf_tick);
struct sched_class preprio_class = POLICY("PrePriority", priority_next, priority_tick);
