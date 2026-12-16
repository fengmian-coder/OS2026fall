# Lab6 成员 A 实验记录：内存管理衔接与 RR

**成员** 张馨月（2414029）
**分支基线** `lab6` 的 `38e4efb`，已包含 B 的 PCB 调度字段与通用调度流程。

## 一、内存管理衔接

统一基线提交 `28ae8c1` 已按函数迁入 First-Fit、物理页初始化、页表分配回滚、SLOB 整页归还、VMA 区间检查及 COW。A 本轮复用这些实现，在同步 B 部分后复验 `hello` 和 `cowtest`。两次均出现 `check_mm_map() succeeded.`、`check_vmm() succeeded.` 和 `init check memory pass.`。用户态写入隔离、`waitpid()` 的 COW 写回和只读页保护仍由原 `cowtest` 覆盖。

## 二、Round Robin 调度

RR 把就绪进程组织为 FIFO 队列。仍可运行的当前进程重新排到队尾，调度器取队首执行。使用固定时间片时，持续就绪的进程大致拥有相同的 CPU 机会。

| 接口 | 本次实现 |
| --- | --- |
| `RR_init()` | 初始化链表和进程计数。已有合法的最大时间片继续使用，零初始化队列使用 `MAX_TIME_SLICE`。 |
| `RR_enqueue()` | 断言节点未入队，插入队尾并更新 `proc->rq` 和数量。无效或耗尽的时间片恢复到队列上限，提前让出时保留剩余时间片。 |
| `RR_dequeue()` | 验证归属，摘链并重新初始化节点，清空 `proc->rq`，减少队列计数。 |
| `RR_pick_next()` | 空队列返回 `NULL`，否则返回队首。通用框架负责摘除选中进程及回退到 idle。 |
| `RR_proc_tick()` | 正的剩余时间片减一，耗尽时设置 `need_resched`，由通用返回路径触发调度。 |

Lab5 的 `schedule()` 扫描全局进程链表并判断状态。Lab6 的同名函数通过调度类接口完成重入队、选取和出队。若继续扫描进程链表，RR 队列的轮转顺序和时间片状态不会发挥作用，Stride 也无法替换选择策略。

RR 的优点是行为容易理解，持续就绪的进程能轮流执行。时间片较短通常改善等待和响应，但会提升上下文切换开销；较长则降低切换频率，却可能拉长短任务的等待。优先级 RR 可用按优先级分层的 FIFO 队列，同层继续轮转，并加入老化机制缓解低优先级饥饿。多核版本还需要每核队列、同步保护、进程迁移和负载均衡；本实验在单核 QEMU 验证。

## 三、验证与集成状态

| 操作 | 实际结果 |
| --- | --- |
| `make -C code -j4`、`git diff --check` | 通过。课程 `testbss.c` 仍有原有的数组越界编译警告。 |
| 在干净临时副本执行 `make -j4`、`timeout 6s make qemu` | `RR_scheduler`、`hello pass.`、内存回收检查通过。超时用于结束内核空闲循环。 |
| 同一副本执行 `make -j4 build-cowtest`、`timeout 6s make qemu` | `cowtest pass.` 和内存回收检查通过。 |
| 在临时副本运行 `tools/inject.py`，仅挂接课程 RR 测试并补上节拍转发，再执行 `make -j4 build-priority`、`timeout 6s make qemu` | 课程 `[Test RR Scheduler] PASS`。额外断言覆盖双进程轮转、队列归属、剩余时间片保留、上限重置及耗尽边界。正式源码中的 B/C 文件和课程测试均未改动。 |
| `make -C code grade` | 注入成功，`build-priority` 链接失败。保留两项原始注入的隔离重跑确认缺少 `stride_sched_class`。本轮无完整课程评分。 |

隔离节拍验证中，`priority.c` 的五个进程累计工作量分别为 920000、864000、876000、900000 和 904000，程序输出 `sched result: 1 1 1 1 1`，符合 RR 不按权重分配份额的预期。累计值受 QEMU 运行环境影响。Stride 的权重比例与完整评分留待 C 部分合入后联调。

本机日志位于 `/tmp/os2026-lab6-a-*.log`，RR 临时源码副本为 `/tmp/os2026-lab6-rr.1Oc9DO`。本轮提示词和排查记录见 [Lab6_memberA_prompt.md](Lab6_memberA_prompt.md)。

### 2026-12-16 三人集成复测

在临时副本中将当前 A/B 代码与 C 分支 `c54b926` 的时钟转发、Stride 实现合在一起。首次评分构建在 `DEBUG_GRADE` 下发现 `init_main()` 调用 `kmonitor()` 时缺少声明，在 `proc.c` 引入 `<kmonitor.h>` 后重跑原始 `make grade`，RR 和 Stride 单测均为 OK，最终 **60/60**。

另一个临时副本在 `sched_init()` 中选择 Stride 后，`priority` 输出 `1 1 2 2 3`。 `cowtest`、`forktest`、`spin` 均完成且通过内存回收检查。两次集成都使用 C 分支的真实实现，公共 `lab6` 尚未合入该分支。
