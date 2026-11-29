# 操作系统实验五：用户程序实验报告（C 功能模块）

> **课程**：操作系统实验（2026 秋）
>
> **仓库与分支**：`fengmian-coder/OS2026fall`，`lab5`
>
> **原分工**：C 模块负责系统调用、陷阱、用户态切换及构建调试。本轮由 A 补做并验证。
>
> **报告日期**：2026-11-30

## 一、实验目的与任务分析

本模块连接用户库和内核的进程管理接口。验收从一次真实的用户态调用开始，检查参数如何进入内核、权限如何切换、结果如何返回，最后验证用户进程能够正常退出并回收资源。

## 二、实验环境、仓库与分工

使用 WSL2 Ubuntu 22.04、RISC-V GCC 15.1.0、GNU Make 4.3、QEMU 7.0.0、宿主 GDB 与 RISC-V GDB。A 提供地址空间复制，B 提供用户程序装载和 `do_*` 进程接口，C 模块负责接通这些接口。

本地 `lab5` 从 `d553827` 快进到 `4613246` 后开展集成。该次同步只更新了 B 部分的 `proc.c`。

## 三、系统整体逻辑与调用链

```text
用户库 → ecall → __alltraps → trap → exception_handler
  → syscall → sys_* → do_* → __trapret → sret
```

## 四、功能实现

### 4.1 SPEC 与 Prompt 设计

按指导书使用 `a0` 传调用号并接收返回值，`a1–a5` 传参数。保留内核态陷阱路径，验证用户态陷阱的栈和寄存器恢复。测试覆盖非法调用号、用户指针、有效 exec 和真实双 GDB 跟踪。实际任务与交互摘要见 [prompt.md](prompt.md)。

### 4.2 核心实现

- U 态 `ecall` 进入 `exception_handler()` 后先将 `epc` 加 4，再以 `a0` 为调用号、`a1–a5` 为参数分发，将返回值写回 `a0`。越界或空槽返回 `-E_INVAL`。`wait`、`exec` 的用户指针由现有进程接口检查。页表诊断显示已映射用户虚址及 R/W/X 权限。
- 运行 U 态时，`sscratch` 保存内核栈顶。陷入时交换 `sp` 与 `sscratch`，把原用户栈写入 trapframe，在进入 C 代码前将 `sscratch` 清零。S 态陷入时沿用原内核栈。恢复时依据保存的 `SPP` 重建 `sscratch`，恢复寄存器后执行 `sret`。`trap()` 保留嵌套 trapframe，并在返回 U 态前处理调度和退出标记。
- 用户库以固定宽度的寄存器约束传参和接收返回值，解决模板变参封装读取未传参数以及用 64 位存储写入 32 位返回对象的问题。
- 评分与交互运行统一使用当前环境可启动的 QEMU `-kernel` 路径。评分在独立临时目录编译，GDB 服务绑定回环地址。

## 五、测试方法、结果与分析

### 5.1 构建、运行和课程评分

| 实际操作 | 结果 |
| --- | --- |
| `make -C code` 和 `git diff --check` | 通过。干净构建可见课程 `testbss.c` 的数组越界警告。 |
| `timeout 6s make -C code qemu` | `hello pass.`、进程退出、内存回收检查均出现。内核随后处于空闲循环，由 timeout 结束。 |
| 在临时源码副本执行 `make -C "$t" build-cintegration`，再用 QEMU 启动镜像 | 通过。64 位非有效调用号返回 `-E_INVAL`，非法 exec 参数被拒绝，有效 exec 将原用户映像替换为内嵌的 hello ELF，且 PID 保持为 2。专项用例也执行真实的 `divw` 检查除零结果。 |
| `make -C code grade` | 初测 **116/130**。修复两项问题后复测 **130/130**，13 个课程用例全部通过。 |

`divzero` 的测试表达式是 C 的 `1 / zero`，除零在 C 中属于未定义行为。初测的反汇编显示编译器把该表达式编成比较和选择。独立用户程序执行真实的 `divw` 得到 `-1`。

`forktest` 初测完成了 32 个子进程的创建、退出与等待，输出 `forktest pass.`，但 init 的空闲页检查记录为 `31581 -> 31579`。仅在临时副本中给 `slob_alloc()` 的扩容路径添加日志，观察到该轮恰好从 PMM 取得两页 arena，并由 SLOB 保留。

### 5.2 AI 辅助排查与评分问题修复

- SLOB 现在只合并同一页内的相邻空闲块，完全空闲的页从链表摘除后归还给 PMM。扩容时新插入的页留给当前分配请求。在临时副本执行 `make -C /tmp/os2026-slob-test.4ngKN2 build-forktest`，再用 `timeout 6s qemu-system-riscv64 -machine virt -nographic -bios default -kernel /tmp/os2026-slob-test.4ngKN2/bin/ucore.img` 启动。两轮测试验证了部分释放时页面仍可访问、全部释放后空闲页数恢复，以及整页归还后可再次分配。课程 `forktest` 同时输出 `init check memory pass.`。仅修复 SLOB 后，完整评分为 **123/130**。
- 使用 GCC 15.1.0 对原始 `divzero.c` 分别用 `-O0`、`-O1`、`-O2` 生成汇编，只有 `-O0` 保留 `divw`。Makefile 对该用例单独指定 `-O0`，原始用例和断言保留。用 `riscv64-unknown-elf-objdump -d code/obj/__user_divzero.out` 确认最终 ELF 执行 `divw`。该编译选项针对当前工具链的实测行为，C 源表达式本身仍是未定义行为。

![图 1：QEMU 用户程序运行输出](images/lab5_qemu_hello.png)

![图 2：课程评分 130/130](images/lab5_grade_130.png)

两张配图由实际终端输出节选生成。

## 六、双 GDB 分支任务

检查 QEMU 7.0.0 源码并使用宿主 GDB 运行带调试符号的 QEMU，参数为 `-machine virt -nographic -bios default -kernel bin/ucore.img -S -gdb tcp:127.0.0.1:9234`。目标 GDB 连接同一端口，加载 `obj/__user_hello.out`，根据反汇编在 `sys_putc` 的 `ecall` 和 `__trapret` 的 `sret` 设置硬件断点。宿主 GDB 条件断点匹配 `helper_raise_exception` 的 U 态异常号与客体 PC，以及 `helper_sret` 的 S 态和目标 `sepc`。

| 观察点 | 实际读数 |
| --- | --- |
| U 态 `ecall` | PC `0x8000a6`，`a0=30`，`a1=72`，宿主 helper 的 `priv=0`、异常号 8 |
| 陷阱入口 | PC `0xffffffffc0200cd0`，`scause=8`，`sepc=0x8000a6` |
| S 态 `sret` | PC `0xffffffffc0200da0`，`sepc=0x8000aa`，`sscratch=0xffffffffc04aa000`，宿主 helper 的 `priv=1`、`SPP=0` |
| 回到用户态 | PC `0x8000aa`，`a0=0`，继续执行下一条指令 |

QEMU 的 `trans_ecall()` 生成异常 helper 调用，`riscv_cpu_do_interrupt()` 按当前特权级解释异常号，完成 S 态委托时写入 `scause`、`sepc` 和 `sstatus` 并跳到 `stvec`。 `trans_sret()` 生成 `helper_sret()` 调用并结束当前翻译块，helper 根据 `SPP` 和 `SPIE` 恢复模式、中断状态与返回地址。两次宿主回溯均从 QEMU 的 `code_gen_buffer` 进入 helper，显示这里执行的是 TCG 生成的代码。Lab2 双 GDB 使用同样的客体与宿主观察方式，本次关注的是特权切换和异常返回。


![图 3：客体 GDB 观察调用和返回](images/lab5_gdb_guest.png)

![图 4：宿主 GDB 观察 QEMU helper 的实际调用栈](images/lab5_gdb_host.png)

## 七、操作系统原理与尚未覆盖的内容

`sscratch` 把用户栈与内核栈切换衔接起来；trapframe 保存跨特权级返回所需的状态，调用约定决定传参和返回值的寄存器。当前测试覆盖单核 QEMU 上的系统调用、异常返回与调度，后续 [COW Challenge](lab5_cow_challenge.md) 已验证写缺页，多核 TLB 同步仍未覆盖。

## 八、实验总结

通过同时记录客体的 PC、异常号和宿主 helper 的实参，可以把用户程序的一次字符输出和底层特权级切换对应起来。评分排查也表明，程序输出、物理页统计和编译后的指令需要分别核对。
