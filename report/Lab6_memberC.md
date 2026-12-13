# Lab6 成员 C 实验记录（2411785）

## 1. 从陷阱到调度

基线为 lab6 的 28ae8c1。对照 lab5 的 75998b4 后确认，公共分支已经迁移了 trapentry.S 的 U/S 双栈和 syscall.c 的系统调用表，因此保留现有实现。用户态进入陷阱时通过 sscratch 取内核栈，内核态陷阱继续使用当前栈。stval 存入 tf->tval，缺页路径将它传给 do_pgfault。系统调用从 a0 读取编号，a1 至 a5 传参，返回值写入 a0。SYS_gettime 按 ticks × 10 返回毫秒，SYS_lab6_set_priority 修改当前进程的权重。

我修改了 trap.c 的 IRQ_S_TIMER 分支。先设置下一次时钟事件，再执行 ticks++，current 有效时调用 sched_class_proc_tick(current)。框架对 idleproc 单独设置重调度标志，普通进程进入当前调度类的 proc_tick。返回用户态前，trap 检查 need_resched 并调用 schedule。这样中断负责计时，调度类决定时间片何时用完，通用框架负责切换。

## 2. Stride 实现

在 default_sched_stride.c 实现 stride_sched_class，名称为 stride_scheduler。运行队列保存斜堆根指针，每个 PCB 内嵌一个堆节点。这样读堆顶只需 O(1)，插入和删除的均摊复杂度为 O(log n)。

| 接口 | 处理方式 |
| --- | --- |
| proc_stride_comp_f | 用 le2proc 取得 PCB，无符号相减后转 int32_t，再返回 -1、0 或 1。skew_heap_merge 明确判断是否等于 -1。 |
| stride_init | 初始化链表，清空堆根和计数，保留 sched_init 设置的最大时间片。 |
| stride_enqueue | 检查未在队，插入斜堆，耗尽或超出上限的时间片恢复为上限，保留合法余量，设置 rq 并增加计数。 |
| stride_dequeue | 检查所属队列并删除节点，重置节点指针、清空所属队列并减少计数。 |
| stride_pick_next | 空堆返回 NULL，否则取堆顶并增加步长。权重为零按 1 处理，整数除法得到零时最少加 1。由 schedule 紧接着将选中者出队。 |
| stride_proc_tick | 正时间片减一，到零置 need_resched，重复调用不会减成负数。 |

### 为什么长期份额与优先级成正比

设所有进程同时从零开始，始终就绪、权重固定，每次选中都用满同样的时间片。权重 w 的每次增量约为 B/w，选中 n 次后累计值约为 nB/w。每次只增加最小值，旧最大值至多比旧最小值大一个最大步长，新值同样不超过这个界，新最小值不会降低。由归纳可知，累计值之间的差不超过最大步长。因此经过足够多轮后，各进程的 n/w 近似相同。整数除法带来舍入，阻塞、动态改权和提前退出会影响短期结果。

### 回绕与边界

B 取 0x7FFFFFFF，最大步长小于 2^31。若两个逻辑累计值相差不足半个 32 位周期，就可以用模 2^32 的差判断先后。例如 0xfffffff0 比回绕后的 0x10 早 32 步，二者无符号相减再转有符号为 -32。直接比较原值会选错。上述证明针对固定就绪集合。长期睡眠后重新加入的旧值可能超出半周期，通用系统还需在唤醒时同步虚拟进度，本实现没有改动公共唤醒策略。

## 3. 实测与限制

环境为 RV64 GCC 14.2、QEMU 10.0.13、OpenSBI 1.6。日志均位于 evidence/lab6-C。下列三组测试的适用范围不同。

1. **公共基线加 C 的改动**。make 编译通过两个目标文件，链接缺少 schedule 和 default_sched_class。make qemu 未进入模拟器，make grade 在 build-priority 失败。见 baseq、baseg。GCC 14 还发现 DEBUG_GRADE 下 proc.c 调用 kmonitor 没有声明，见 err。请 B 在 proc.c 引入 kmonitor.h。
2. **独立算法测试**。在仓库根目录运行 bash evidence/lab6-C/run.sh code。直接编译本次 Stride 源码与仓库斜堆，检查空队列、跨回绕、零及极大权重、时间片保留和耗尽、出队清理。连续选择 150000 次，权重 1 至 5 各获 10000、20000、30000、40000、50000 次，断言通过，见 host。
3. **临时联调副本**。用临时 RR 和 schedule 补足依赖，PCB 沿用基线的清零初始化。先运行 RR，再切到 Stride，各执行 make build-priority 和 make qemu。见 rrlog、slog。输出内存检查通过后由 timeout 结束模拟器。评分时在副本补入 kmonitor.h，执行原版 make grade 得 60/60，见 grade2。日志有 sed 管道告警，评分项均为 OK。临时依赖未提交，结果仅用于验证 C 的实现，合并后需重新评分。

| 子进程权重 | RR 的 acc | Stride 的 acc |
| --- | ---: | ---: |
| 1 | 872000 | 456000 |
| 2 | 812000 | 700000 |
| 3 | 808000 | 876000 |
| 4 | 892000 | 1156000 |
| 5 | 848000 | 1340000 |

priority.c 中父进程先设权重 6，创建五个子进程。各子进程在首次运行时设置权重，每循环 4000 次检查一次系统时间，超过 2000 ms 后退出，父进程通过 waitpid 取回计数。RR 得到 1 1 1 1 1，Stride 得到 1 2 2 3 3。程序以第一个计数为基准取整，acc 是工作量的近似值。首次被选中时子进程还没设置自身权重，且测试共用绝对截止时间，只有约 40 个五节拍时间片，短期比例偏离理论值。原版评分检查接口与输出，不能单凭分数证明精确比例。

## 4. 原理联系和联调

本实验把抢占式调度分成时钟计费、策略选择和上下文切换。权重决定长期调度份额，时间片限制单次连续运行时长。多核负载均衡、实时任务截止期保证和优先级继承尚未涉及。

请 B 确保 PCB 的 rq 为空、堆节点初始化、stride 清零，schedule 在屏蔽中断的区间内先将仍可运行的非空闲进程入队，再选择并立即出队，空队列回退到 idleproc。先验证 RR，再由 B 切换到 stride_sched_class。每次切换后在 code 下执行 make clean、make、make build-priority、make qemu，观察内存检查后按 Ctrl+A 再按 X 退出，最后运行 make grade。直接执行默认 make qemu 会启动 hello。
