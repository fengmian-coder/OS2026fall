// Host checks use the real kernel callbacks, a manual tick clock and mock PCBs.
#include <proc.h>
#include <assert.h>
#include <challenge.h>
volatile size_t ticks;
extern int printf(const char *, ...);
void __panic(const char *file, int line, const char *fmt, ...) {
    printf("Assertion failed at %s:%d\n", file, line);
    __builtin_trap();
}
int main(void) {
    struct sched_class *classes[] = {&fifo_class, &sjf_class, &priority_class,
                                    &hrrn_class, &srtf_class, &preprio_class};
    for (int i = 0; i < 6; i++) {
        struct sched_class *s = classes[i];
        struct run_queue q = {0};
        struct proc_struct a = {0}, b = {0}, c = {0};
        list_init(&a.run_link);
        list_init(&b.run_link);
        s->init(&q);
        assert(!s->pick_next(&q) && !q.proc_num);
        ticks = 0;
        a.ch_hint = b.ch_hint = c.ch_hint = 4;
        a.lab6_priority = b.lab6_priority = c.lab6_priority = 1;
        s->enqueue(&q,&a);
        s->enqueue(&q,&b);
        assert(s->pick_next(&q) == &a && q.proc_num == 2);
        s->proc_tick(&q, &c);
        assert(!c.need_resched);
        s->dequeue(&q,&b);
        assert(q.proc_num == 1 && !b.rq && list_empty(&b.run_link));
        s->dequeue(&q,&a);
        assert(!s->pick_next(&q) && q.proc_num == 0);

        // A waited 10 ticks for 8 ticks of work, B waited 1 for 2.
        a.ch_hint = 8;
        b.ch_hint = 2;
        b.lab6_priority = 5;
        s->enqueue(&q,&a);
        ticks = 9;
        s->enqueue(&q,&b);
        ticks = 10;
        assert(s->pick_next(&q) == ((s == &hrrn_class || s == &fifo_class) ? &a : &b));
        s->proc_tick(&q,&c);
        assert(!!c.need_resched == (s == &preprio_class || s == &srtf_class));
        if (s == &srtf_class) {
            c.need_resched = 0;
            c.ch_used = 3;
            s->proc_tick(&q,&c);
            assert(!c.need_resched);
        }
        s->dequeue(&q,&a);
        s->dequeue(&q,&b);
        a.ch_hint = 0;
        s->enqueue(&q,&a);
        assert(s->pick_next(&q) == &a);
        s->dequeue(&q,&a);
        printf("%s PASS\n", s->name);
    }
}
