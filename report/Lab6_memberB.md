# Lab6 进程调度实验报告（成员 B）

姓名：贾璐菡
学号：2412074

## 一、实验目标与个人分工

本次实验在前序实验基础上完善 uCore 进程调度机制，实现通用调度框架与具体调度算法的分离。

本人负责前序进程管理代码衔接、PCB 调度字段初始化、schedule() 实现、调度算法切换及相关测试。

## 二、前序代码检查与衔接

本次开发基于 Lab6 统一基线 28ae8c1，参考 Lab5 最终版本 75998b4。

通过 Git diff 比较发现，小组基线已经恢复了大部分前序进程管理代码。因此没有直接覆盖 Lab6 文件，而是检查已有实现的完整性。

检查确认保留了进程创建、用户程序加载、进程等待、退出、终止和 COW 地址空间复制相关功能。

switch.S 中保存和恢复 ra、sp、s0 至 s11 的顺序与 struct context 一致，无需重复修改。

此外，发现 set_proc_name() 使用固定长度 memcpy，可能读取超过短字符串的有效范围。因此恢复了 Lab5 中按实际字符串长度复制的安全实现。

## 三、PCB 调度字段初始化

在 alloc_proc() 中保留原有 PCB 初始化逻辑，增加以下代码：

    proc->rq = NULL;
    list_init(&(proc->run_link));
    proc->time_slice = 0;
    skew_heap_init(&(proc->lab6_run_pool));
    proc->lab6_stride = 0;
    proc->lab6_priority = 1;

| 字段 | 初始值 | 作用 |
|---|---|---|
| rq | NULL | 所属运行队列 |
| run_link | 空链表节点 | RR 队列节点 |
| time_slice | 0 | 剩余时间片 |
| lab6_run_pool | 初始化斜堆节点 | Stride 优先队列节点 |
| lab6_stride | 0 | 累计调度步进值 |
| lab6_priority | 1 | 默认进程优先级 |

新建进程尚未进入运行队列，因此 rq 设置为空。时间片由具体算法在入队时分配。默认优先级设置为 1，可以避免 Stride 步长计算时出现除零问题。

链表节点和斜堆节点使用框架提供的接口初始化，而不是仅依赖 memset。

## 四、调度器框架分析

### 4.1 sched_class 结构体

| 函数指针 | 作用 | 调用时机 |
|---|---|---|
| init | 初始化运行队列 | 系统启动 |
| enqueue | 可运行进程入队 | 进程唤醒或重新调度 |
| dequeue | 进程出队 | 选中下一进程后 |
| pick_next | 选择下一进程 | schedule 执行期间 |
| proc_tick | 处理时钟节拍 | 时钟中断 |

使用函数指针可以将通用调度机制与具体调度策略分离，方便增加或切换调度算法。

### 4.2 run_queue 结构体

Lab5 通过遍历全局 proc_list 选择可运行进程，没有 Lab6 中独立的通用运行队列结构。

Lab6 的 run_queue 包含 run_list、proc_num、max_time_slice 和 lab6_run_pool。

RR 使用链表维护进程顺序，Stride 使用斜堆组织优先队列。不同调度算法使用对应的数据结构。

### 4.3 schedule() 实现

    void schedule(void)
    {
        bool intr_flag;
        struct proc_struct *next;

        local_intr_save(intr_flag);
        {
            current->need_resched = 0;

            if (current->state == PROC_RUNNABLE) {
                sched_class_enqueue(current);
            }

            if ((next = sched_class_pick_next()) != NULL) {
                sched_class_dequeue(next);
            }

            if (next == NULL) {
                next = idleproc;
            }

            next->runs++;

            if (next != current) {
                proc_run(next);
            }
        }
        local_intr_restore(intr_flag);
    }

首先关闭本地中断，保护调度状态与运行队列。清除当前进程的 need_resched 标记。

如果当前进程仍处于可运行状态，则通过统一接口重新入队。包装函数会排除 idleproc，阻塞或退出的进程不会重新入队。

随后选择下一进程并将其出队。如果队列为空，则使用 idleproc。

最后更新 runs，仅在下一进程与当前进程不同时执行上下文切换。

### 4.4 调度器初始化与协作关系

内核启动时的相关调用顺序为：

    sched_init()
        -> proc_init()
        -> clock_init()
        -> intr_enable()
        -> cpu_idle()

sched_init 负责绑定调度类、设置最大时间片并初始化运行队列。

proc_init 创建初始进程，do_fork 创建的新进程通过 wakeup_proc 转换为可运行状态并加入运行队列。

必须先初始化调度器，再创建进程，避免访问尚未初始化的运行队列。

### 4.5 调度流程与 need_resched

    时钟中断
        |
        v
    interrupt_handler()
        |
        v
    sched_class_proc_tick(current)
        |
        v
    具体调度算法处理时间片
        |
        v
    时间片是否耗尽？
        | 是
        v
    设置 need_resched
        |
        v
    trap 返回用户态前检查调度标记
        |
        v
    schedule()
        |
        v
    仍可运行的当前进程重新入队
        |
        v
    pick_next()
        |
        +-- 队列为空 --> idleproc
        |
        +-- 选中进程 --> dequeue()
        |
        v
    更新 runs
        |
        v
    必要时 proc_run() -> switch_to()

如果时间片未耗尽且没有其他调度请求，则可以继续执行当前进程。

need_resched 表示需要重新调度，而不是设置标记后立即进行上下文切换。

### 4.6 调度算法切换

RR 使用：

    sched_class = &default_sched_class;

Stride 使用：

    sched_class = &stride_sched_class;

只需要改变 sched_init 中的调度类绑定，再重新编译启动，不需要修改 schedule 的通用实现。

个人开发分支保留默认 RR 绑定。Stride 测试在独立 worktree 中完成，避免污染个人分支。

## 五、实验测试与结果

### 5.1 编译与代码检查

proc.c、switch.S、sched.c 均编译通过。

git diff --check 检查通过。

个人核心代码提交号为 554c03a，共修改两个文件，新增 59 行，删除 3 行。

在独立工作区集成成员 C 的提交 c54b926，完成 Stride 环境下的完整系统编译与 QEMU 测试。

### 5.2 priority 测试

| PID | 优先级 | 累计执行次数 acc |
|---|---|---|
| 3 | 1 | 252000 |
| 4 | 2 | 432000 |
| 5 | 3 | 572000 |
| 6 | 4 | 764000 |
| 7 | 5 | 924000 |

实际输出为 sched result: 1 2 2 3 4。

优先级越高，累计执行次数越多，整体趋势符合 Stride 调度的预期。

实际结果没有严格达到理论比例，可能受到测试时长、进程启动顺序及调度开销影响。acc 是 CPU 使用量的近似指标，而不是直接测量的 CPU 时间。

### 5.3 用户程序回归测试

| 测试程序 | 实际结果 |
|---|---|
| hello | hello pass |
| priority | 五个子进程完成执行 |
| forktest | forktest pass |
| forktree | 实际生成 31 个节点 |
| yield | yield pass |
| exit | waitpid 3 ok，exit pass |
| waitkill | kill parent ok，kill child1 ok |

七项测试均观察到用户进程正常退出及内存检查通过。

forktree 的理论节点数为 1+2+4+8+16=31，与实际结果一致。

五项专项回归测试日志未匹配到 panic、assertion 或 FAIL。

测试证据保存在 evidence/lab6-B，共 15 份日志文件。

### 5.4 测试局限

当前成员 A 的 RR 实现尚未集成，因此暂未完成 RR 联调及完整 make grade 测试。

已有结果说明通用调度框架能够与 Stride 正常协作，但不能覆盖所有调度边界情况。

## 六、Spec、Prompt 与问题处理

本次实验通过明确功能规格、检查实际代码、生成局部修改、编译和运行验证逐步完成。

具体 Spec、Prompt 及问题处理过程见 Lab6_memberB_prompt.md。

## 七、实验知识点与操作系统原理

| 实验知识点 | 对应操作系统原理 |
|---|---|
| proc_struct | 进程控制块 |
| 进程状态字段 | 进程生命周期 |
| switch_to | 上下文切换 |
| need_resched | 抢占式调度 |
| run_queue | 就绪队列 |
| sched_class | 机制与策略分离 |
| local_intr_save | 单核临界区保护 |
| time_slice | 时间片调度 |
| lab6_priority | CPU 资源按权重分配 |

理论中的进程状态转换在本实验中通过 PCB 字段和运行队列操作实现。上下文切换则通过保存和恢复内核寄存器完成。

本实验主要面向单核环境，没有深入实现多核负载均衡、CPU 亲和性、实时调度和优先级反转处理等机制。

## 八、实验总结

通过本次实验，我进一步理解了进程管理与调度机制之间的关系。

相比 Lab5 直接遍历进程链表的方式，Lab6 通过统一调度接口，实现了调度机制与具体算法的分离。

本人完成了 PCB 调度字段初始化、schedule 实现及前序代码兼容性修复，并通过实际编译、Stride 联调和七项用户程序测试验证了现阶段的实现。

后续需要在小组代码集成后完成 RR 联调和完整自动评分。
