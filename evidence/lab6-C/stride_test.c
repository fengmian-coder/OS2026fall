#include "default_sched_stride.c"
extern int printf(const char *, ...);
void __panic(const char *file, int line, const char *fmt, ...) {
    printf("FAIL %s:%d\n", file, line);
    __builtin_trap();
}
int main(void) {
    struct run_queue q = {.max_time_slice = 5};
    struct proc_struct a = {0}, b = {0}, ps[5] = {0};
    int count[5] = {0};
    stride_init(&q);
    assert(!stride_pick_next(&q));
    a.lab6_stride = 0xfffffff0U;
    b.lab6_stride = 16;
    a.time_slice = 3;
    b.time_slice = 99;
    stride_enqueue(&q, &a);
    stride_enqueue(&q, &b);
    assert(a.time_slice == 3 && b.time_slice == 5);
    assert(stride_pick_next(&q) == &a && a.lab6_stride == 0x7fffffefU);
    stride_dequeue(&q,&a);
    b.lab6_priority = 0xffffffffU;
    assert(stride_pick_next(&q) == &b && b.lab6_stride == 17);
    stride_dequeue(&q,&b);
    assert(!a.rq && !b.rq && !q.proc_num && !q.lab6_run_pool);
    for(int i=0;i<2;i++) stride_proc_tick(&q,&a);
    assert(!a.need_resched && a.time_slice==1);
    stride_proc_tick(&q,&a);
    stride_proc_tick(&q,&a);
    assert(a.need_resched && !a.time_slice);
    for(int i=0;i<5;i++){
        ps[i].lab6_priority=i+1;
        stride_enqueue(&q,&ps[i]);
    }
    for(int i=0;i<150000;i++){
        struct proc_struct *p=stride_pick_next(&q);
        stride_dequeue(&q,p);
        count[p-ps]++;
        stride_enqueue(&q,p);
        assert(q.proc_num==5);
    }
    for(int i=0;i<5;i++){
        int delta=count[i]-10000*(i+1);
        printf("weight %d: %d\n",i+1,count[i]);
        assert(delta>=-1 && delta<=1);
        stride_dequeue(&q,&ps[i]);
    }
    assert(!q.proc_num && !q.lab6_run_pool);
    printf("PASS\n");
}
