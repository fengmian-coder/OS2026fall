# 操作系统实验五：写时复制 Challenge

## 一、实验目标与设计

普通 fork 先让父子共享物理页，只在写入时将页面私有化。父子各自维护独立的 VMA 和根页表。两边原本可写的用户页在 fork 成功后清除 `PTE_W` 并设置软件位 `PTE_COW`。真正只读的代码或数据页共享原页，保留原权限。

初始用户 ELF 在构建时链接进内核镜像。运行时 `load_icode()` 按程序头建立用户映射并装入段内容。Lab5 由内核从自身镜像取得程序，常见系统的 exec 通常从文件系统读取映像。

## 二、状态转换与资源管理

| 当前状态 | 事件 | 结果 |
| --- | --- | --- |
| 私有可写 | fork 成功 | 父子指向同一物理页，两个 PTE 变为只读 COW，引用数加一 |
| 共享 COW | 进程写入，引用数大于 1 | 分配新页、复制内容，写方恢复可写，旧页引用数减一 |
| COW 映射只剩一个引用 | 最后一个映射写入 | 直接恢复原物理页的写权限，引用数保持为 1 |
| 真实只读 | 写入 | 由用户异常路径结束进程 |
| 共享 COW | 私有页分配失败 | 页表项和引用计数保持原值，用户缺页路径用 `-E_NO_MEM` 退出 |
| 任一有效映射 | 进程退出 | 解除映射并减少引用，最后一个引用释放物理页 |

`dup_mmap()` 在源地址空间锁保护下先完成子页表与 VMA 分配。所有分配成功后才提交父子页权限变化并刷新 TLB。失败时只撤销已经建立的子映射，父进程旧权限保留。`do_pgfault()` 只处理用户态存储缺页，且要求 VMA 允许写入、PTE 显式带 COW。处理成功后重试原指令。

`copy_to_user()` 使用同一写权限和私有化逻辑。在 `waitpid()` 回写退出码前，先准备目标范围涉及的页，再拷贝字节。COW 并发权限错误的根源是权限检查、页引用与写入没有保持一致。本实验以源地址空间锁、COW 标记、引用计数及页表修改后的 TLB 刷新来维护这组条件。验证范围是课程的单核内核；多核 TLB shootdown 和 Linux 内核漏洞复现未验证。

## 三、测试与结果

- `make -C code` 完成构建。用 `riscv64-unknown-elf-objdump -d code/obj/__user_divzero.out` 复核 GCC 15.1.0 生成的 `divw`（`0x80051a`）。在独立副本执行 `make build-divzero` 后启动 QEMU，实际输出 `value is -1.` 和 `init check memory pass.`。
- 在独立副本执行 `make build-cowtest`，再以 `timeout 6s qemu-system-riscv64 -machine virt -nographic -bios default -kernel bin/ucore.img` 启动。用户程序覆盖父子隔离、`waitpid` 写回、真实只读代码段保护，输出 `cowtest pass.` 和 `init check memory pass.`。测试结束后内核进入空闲循环，QEMU 由 timeout 结束。
- 在另一个源码副本启用现有 Lab4 分配失败注入，分别让 fork 的四处页表分配和一次 COW 写缺页分配失败。断言检查原 PTE、物理页引用、只读拒绝、单引用原页复用及最终空闲页数。QEMU 正常退出，Lab4 回滚与 COW 专项断言均通过。
- 最终 `make -C code grade` 返回 **130/130**，课程用例原样保留。

![图：COW 用户态测试与内核故障注入的实际日志节选](images/lab5_cow_validation.png)
