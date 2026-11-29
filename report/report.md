# 操作系统实验五：用户程序实验报告

> **课程**：操作系统实验（2026 秋）
>
> **实验名称**：Lab5 用户程序
>
> **小组仓库**：[fengmian-coder/OS2026fall](https://github.com/fengmian-coder/OS2026fall)
>
> **实验分支**：`lab5`；A 部分提交 `d553827`，B 部分合并提交 `4613246`，C 部分和评分修复在本地集成后验证
>
> **报告日期**：2026-11-30

## 一、实验目的与任务分析

Lab4 已能创建和调度内核线程。Lab5 在此基础上建立用户地址空间，装载第一个用户程序，允许程序通过系统调用请求内核服务，并实现进程复制、退出、等待和回收。实验的完整验证是：内核能启动用户程序，用户程序能进入和返回内核，子进程能独立执行，退出后资源能够回收。

## 二、实验环境、仓库与分工

| 项目 | 环境或内容 |
| --- | --- |
| 开发环境 | Windows + WSL2 Ubuntu 22.04，VS Code |
| 体系结构 | RISC-V 64 位，Sv39 |
| 工具 | RISC-V GCC 15.1.0、GNU Make 4.3、QEMU 7.0.0、宿主 GDB 和 RISC-V GDB |
| 核心验收 | 构建、QEMU 运行、课程评分、双 GDB 调试 |

| 成员 | 分工 | 主要文件 |
| --- | --- | --- |
| A 张馨月（2414029） | 物理内存、虚拟内存和地址空间复制 | `kern/mm/pmm.c`、`kern/mm/vmm.c` |
| B 贾璐菡（2412074） | 用户进程创建、ELF 装载和进程生命周期 | `kern/process/proc.c`、`kern/process/proc.h` |
| C 李文慧（2411785） | 系统调用、陷阱、用户态切换及构建调试 | `kern/syscall/`、`kern/trap/`、`user/libs/`、Makefile 与评分启动脚本 |

表格记录原小组分工。C 模块由 A 按本轮协作要求补做并进行集成验证。B 部分由 [PR #25](https://github.com/fengmian-coder/OS2026fall/pull/25) 合入公共分支。

## 三、系统整体逻辑与调用链

```text
kern_init → proc_init → init_main → user_main
  → kernel_execve → do_execve → load_icode → forkrets → sret
  → 用户程序 → ecall → __alltraps → trap → exception_handler → syscall
      fork → do_fork → copy_mm → dup_mmap → copy_range
      exit → do_exit → 唤醒父进程 → do_wait → 回收子进程
  → __trapret → sret → 用户态继续运行
```

用户程序在构建时编译为独立 ELF，再作为字节数据链接进内核镜像。运行时 `load_icode()` 从内嵌 ELF 建立用户地址空间，按段权限装载内容并清零 BSS。常见系统通常从文件系统读取可执行文件，Lab5 的第一个程序由内核直接从镜像取得。

## 四、功能模块一：系统调用与陷阱（C 模块）

**SPEC 与 Prompt。** 限定使用课程寄存器 ABI，覆盖九个系统调用、非法调用号、U/S 态陷阱栈和返回路径。AI 辅助任务以 [提示词与调试记录](prompt.md) 中的实际要求为依据。

**核心实现。** U 态 `ecall` 到达 `exception_handler()` 后将 `epc` 加 4，`syscall()` 从 trapframe 的 `a0` 取调用号，从 `a1–a5` 取参数，再把结果写回 `a0`。`trapentry.S` 使用 `sscratch` 在进入内核时取回内核栈，返回时根据 `SPP` 恢复相应栈约定。用户态异常进入退出流程；返回 U 态前检查退出标记和调度请求。详细流程与寄存器读数见 [C 部分专项报告](lab5_memberC_report.md)。

## 五、功能模块二：创建与装载首个用户进程（B 模块）

**SPEC。** 内核线程经 `kernel_execve()` 替换当前进程映像。ELF 段、BSS、用户栈和入口地址需与 trapframe 一致，才能用统一路径进入 U 态。

**核心实现。** `do_execve()` 检查参数并准备新映像，`load_icode()` 建立用户地址空间，设置入口、用户栈和返回特权级。首次切换通过 `forkrets` 进入异常返回路径。父线程 `init_main()` 等待并回收用户进程。专项测试还验证了一个已经在 U 态运行的程序可以用 `exec` 切换到另一个 ELF，并保持原 PID。

## 六、功能模块三：复制用户进程（A、B 模块）

**SPEC 与 Prompt。** 普通 fork 要保留 VMA 边界、权限和空洞；父子数据页独立，任一步失败都要撤销此前复制的资源。实际要求与故障注入过程见 [A 部分提示词](lab5_memberA_prompt.md)。

**核心实现。** `do_fork()` 初始化子 PCB、内核栈和 trapframe。`copy_mm()` 在源地址空间加锁后调用 `dup_mmap()`，后者复制各 VMA 并调用 `copy_range()`。页复制复用 Lab4 的 `page_insert()` 维护引用计数，失败路径按页表与 VMA 两个层次回收资源。父进程得到子 PID，子进程从 fork 返回 0。专项验证见 [A 部分实现报告](lab5_memberA_report.md)。

## 七、功能模块四：退出、等待与进程控制（B、C 模块）

**SPEC。** 进程退出释放用户地址空间，记录退出码并进入僵尸态；父进程等待时完成最终回收。主动让出 CPU 和终止请求须与调度、等待状态配合。

**核心实现。** `do_exit()` 释放地址空间，将孤儿交给 `initproc` 并唤醒等待的父进程。`do_wait()` 在确认子进程已退出后读取退出码、释放内核栈和 PCB。`do_yield()` 请求调度，`do_kill()` 标记退出并唤醒可中断等待者，陷阱返回路径处理退出标记。

## 八、AI 辅助过程中的问题与修复

| 实际现象 | 排查与修复 | 验证 |
| --- | --- | --- |
| 评分启动停在 OpenSBI，沙箱下 GDB 监听也失败 | 分别检查 QEMU 加载方式与回环端口权限，评分改用已验证的 `-kernel` 方式 | 评分成功启动客体并取得结果 |
| `divzero` 缺少预期除法输出 | 反汇编确认优化构建未生成 `divw`，当前 GCC 下只为该用例加 `-O0` | 最终 ELF 含 `divw`，评分通过 |
| `forktest` 完成 32 个子进程但空闲页少两页 | 临时日志确认 SLOB 扩容取两页，修改分配器以归还完全空闲的页 | 交错释放、整页归还、重用及课程 `forktest` 均通过 |

组内可查的提示词与实际交互见 [prompt.md](prompt.md)。B 模块的个人 AI 交互记录未汇入本报告。

## 九、测试方法、结果与分析

### 9.1 构建与 QEMU 运行

```bash
make -C code
timeout 3s make -C code qemu
make -C code grade
```

QEMU 运行 `hello`，输出 PID 2、`hello pass.`、所有用户进程退出及内存检查通过。内核随后进入空闲循环，由 `timeout` 结束本轮运行。以下配图由实际终端日志节选生成。

![图 1：QEMU 启动、hello 输出及回收检查](images/lab5_qemu_hello.png)

### 9.2 课程自动评分

初测 **116/130**。修复 SLOB 后为 **123/130**。再处理当前工具链的 `divzero` 编译行为后，13 个课程用例全部通过，最终 **130/130**。课程测试源码及评分断言保留。

![图 2：13 个课程用例和最终 130/130 评分](images/lab5_grade_130.png)

### 9.3 双 GDB 分支任务

客体 GDB 加载 `obj/__user_hello.out` 的符号，观察 `sys_putc` 从 `ecall` 进入 `__alltraps`，再经 `sret` 回到下一条用户指令。宿主 GDB 同时观察 QEMU 的异常与返回 helper，回溯进入 TCG 生成的代码。具体步骤、`sepc/scause/sscratch` 读数和宿主证据见 [C 部分双 GDB 记录](lab5_memberC_report.md#六双-gdb-分支任务)。

![图 3：客体 GDB 的 ecall、陷阱入口与 sret 返回](images/lab5_gdb_guest.png)

## 十、实验涉及的重要操作系统知识

| 知识点 | 代码对应 | 观察 |
| --- | --- | --- |
| 特权隔离与 ABI | `syscall()`、`trapentry.S` | 用户寄存器携带请求，内核验证和处理后通过 trapframe 返回结果。 |
| 进程映像与虚拟内存 | `load_icode()`、`dup_mmap()` | exec 建立新程序的地址空间，fork 复制当前运行映像及其合法访问范围。 |
| 僵尸态与父进程回收 | `do_exit()`、`do_wait()` | 退出后保留退出码供父进程读取，最终清理由父进程完成。 |
| 内存分配层次 | SLOB 与 PMM | 小块释放回 SLOB 后，只有整页归还才增加 PMM 的空闲页统计。 |
| 模拟器指令翻译 | QEMU TCG 和 RISC-V helper | 客体单步观察架构行为，宿主断点显示这些行为如何由软件实现。 |

## 十一、Challenge 与尚未覆盖的内容

COW 扩展已接入普通 fork，覆盖写缺页和内核写回用户缓冲区。实现、状态转换和测试见 [COW Challenge 报告](lab5_cow_challenge.md)。

按需分页、页面置换、文件系统加载和多核并发回收也在本次验证范围之外。`divzero` 的 `-O0` 设置经过当前工具链验证，C 源表达式的可移植性仍有限。

## 十二、实验总结

从首个 ELF 装载到父进程回收子进程，本实验把 Lab2 的页分配、Lab3 的陷阱处理和 Lab4 的调度连成了完整的用户程序执行路径。双 GDB 核实了特权级切换与返回地址，空闲页对照则帮助区分了进程已退出与底层物理页已归还两个观察结果。
