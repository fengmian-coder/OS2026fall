# Lab6 成员 C 的 Spec、Prompt 与调试记录

本次输入为三人分工、迁移截图、手册、骨架及仓库地址。下面是按模块整理的完整可复用提示词，供报告复现，不是额外对话的逐字记录。

## 功能模块一的中断部分

**Spec**　保留已有 U/S 栈切换、tval、缺页和系统调用路径。每个 S 态定时器中断重装一次定时器，计时一次，current 非空才通知调度类。避免固定周期停机。

**Prompt**

> 以 fengmian-coder/OS2026fall 的 lab6 分支为基线，按函数对照 lab5 的 75998b4。只处理成员 C 的 trap.c、trapentry.S、syscall.c，已经迁移正确的部分不要重复覆盖。检查 sscratch、tval、用户 ecall、取时和设置优先级。修改 interrupt_handler 的 IRQ_S_TIMER，依次调用 clock_set_next_event、递增 ticks、在 current 有效时调用 sched_class_proc_tick(current)。保留用户态返回时的调度检查，避免直接切换进程，排查 DEBUG_GRADE 提前停止。保留 lab6 function1-2 并填入 2411785。说明改动、测试和依赖。

## 功能模块三

**Spec**　以斜堆维护可运行进程，按最小累计值选取，用权重的倒数决定增量，分离选择和删除，保证队列状态和时间片正确。

**Prompt**

> 阅读 sched.h、proc.h、skew_heap.h、tools/test_lab6.c 和 user/priority.c，在 default_sched_stride.c 的 lab6 function3 标记处填学号 2411785，实现 proc_stride_comp_f、stride_init、stride_enqueue、stride_dequeue、stride_pick_next、stride_proc_tick 和名为 stride_scheduler 的 stride_sched_class。使用 le2proc 和已有斜堆，比较器必须返回 -1、0、1。BIG_STRIDE 取 0x7fffffff，先无符号相减再按 int32_t 判断符号。处理空堆、零权重、过大权重、时间片耗尽和剩余时间片。同步堆根、rq、proc_num，选中只更新步进值，由框架随后出队。不要改动 A、B 的文件。测试跨回绕和 1 至 5 权重的长期选择次数，结合 priority.c 说明短期偏差，区分独立验证和公共分支验收。

## 检查与修复

- 基线每个 tick 强制重调度，会使五节拍上限失效。改成统一回调后检查时间片从 3 到 0 的标记变化。
- 基线 print_ticks 在 DEBUG_GRADE 下到 100 ticks 就 panic，约 1 秒，早于 priority 的 2 秒截止时间。移除旧测试出口，副本实际运行到 2020 ms 并通过内存检查。
- 首次评分构建失败，复现注入后定位到 proc.c 未声明 kmonitor。仅在临时副本引入头文件后复测通过，提交范围内保留 B 的文件原状。
- 比较器若直接返回差值，斜堆会把 -32 等负数处理错误。实现时已将返回值规范化，跨回绕断言通过。这是预防性检查。未观察到额外的 Stride 代码断言失败。
