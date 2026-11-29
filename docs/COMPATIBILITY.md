# Breeze OS 软件兼容路线图

> 关于「兼容 Edge / Chrome」：这两款浏览器不是单个程序，而是建立在完整
> Windows/Linux 用户态之上的大型软件栈（Win32 / POSIX、图形栈、网络栈、
> 沙箱进程模型、GPU 加速、V8 JIT 等）。在自研裸机内核上直接运行未修改的
> Chrome/Edge 需要实现数万级 API 与驱动，远超玩具操作系统的工程量级。
> 因此 Breeze 采用「分层兼容」策略，并把浏览器作为**原生应用**提供。

## 已实现（v6.0）

| 能力 | 状态 |
| --- | --- |
| ELF32 静态可执行文件加载（链接地址 32 MiB） | ✅ |
| PE32（Windows .exe）加载器：DOS/PE 头、节映射、导入表解析 | ✅ |
| kernel32 兼容子集：ExitProcess / GetStdHandle / WriteFile / WriteConsoleA / GetTickCount / Sleep / GetCommandLineA | ✅ |
| `int 0x80` 系统调用：write / exit / clear / ticks / open / read / write / close / sleep / time / sysinfo | ✅ |
| RAMFS 文件 I/O（open/read/write/close） | ✅ |
| 示例程序 `hello.elf`、`demo.elf`、`fileio.elf`、`winhello.exe`，`run` / `progs` 命令 | ✅ |
| 构建脚本自动交叉编译 ELF 与 PE32 程序并嵌入 ISO | ✅ |
| 原生 Breeze 浏览器（本地 Markup + BMP 图片 + 地址栏键盘输入） | ✅ |

## 下一阶段（v6.x）

1. **扩大 kernel32 子集**：文件 API（CreateFileA/ReadFile/WriteFile/CloseHandle）、
   内存 API（VirtualAlloc/HeapAlloc）、控制台 API（SetConsoleTitleA/GetVersion）。
2. **进程隔离**：从当前 ring0 执行升级到 ring3 + TSS + 每进程地址空间。
3. **图形兼容层**：`user32`/`gdi32` 的窗口与绘制子集，让简单 Win32 GUI 程序运行。
4. **程序管理器**：桌面「程序」应用浏览 ISO 内置程序并运行。

## 关于 Chrome / Edge

- 短期：**Breeze 浏览器**作为系统自带浏览器（本地页面、图片渲染、导航、键盘输入）。
- 中期：PE32 + kernel32 子集可运行命令行工具（编译器、脚本解释器、文本工具等）。
- 长期：只有补全完整 Win32 GUI/COM/网络栈与多进程模型后，才谈得上运行
  Chrome/Edge 这类现代浏览器；这是路线图的远期目标，而非当前版本承诺。

## 兼容性设计原则

- 内核不链接任何宿主库，所有程序通过稳定 ABI（`int 0x80`）调用内核服务。
- 加载器与 ABI 版本化，新增调用号不影响旧程序。
- 程序镜像作为 ISO 资源随版本发布，便于回归测试。
