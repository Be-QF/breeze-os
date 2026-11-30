# Breeze OS 12.0 发布说明

发布日期：2026-11-29

Breeze OS 12.0 是一个完全用 C++ 编写的 32 位 x86 微型操作系统：自带 16 位引导扇区，不依赖 GRUB 或 Linux，构建后直接产出可启动 ISO 光盘镜像，并附带 VMware 虚拟机封装。

## 2.0 新增：Windows 95 风格桌面

- **桌面**：经典青色背景与 7 个程序图标（My Computer / Notepad / Paintbrush /
  Clock / Calculator / System Info / Terminal）。
- **任务栏**：开始按钮、窗口切换按钮、实时时钟；窗口可最小化并在任务栏恢复。
- **开始菜单**：左侧 "Breeze 95" 竖排横幅 + 7 个菜单项（含 Shut Down 退出桌面）。
- **窗口管理器**：3D 立体边框、渐变标题栏、关闭 / 最小化按钮、Z 序切换、
  标题栏拖动、层叠窗口。
- **内置应用**：时钟（指针 + 数字）、记事本（键盘输入与光标）、画图（鼠标拖拽作画）、
  计算器（四则运算）、系统信息、终端、我的电脑。
- **输入**：PS/2 鼠标点击 / 拖动 / 作画，键盘 `F1`–`F6` 快捷键，`Esc` 返回命令行。
- **命令行**：`ui` 进入桌面，`windump` 打印窗口管理器状态。

## 3.0 新增：Windows XP（Luna）风格桌面

- **Luna 主题**：蓝色渐变标题栏、圆角窗口、红色关闭按钮与蓝色任务栏。
- **Bliss 壁纸**：程序化生成的蓝天 + 绿色山丘桌面（缓存后每帧快速合成）。
- **XP 任务栏**：绿色开始按钮（四色徽标）、窗口按钮、通知区域时钟。
- **XP 开始菜单**：两栏布局（左：程序列表；右：我的文档 / 我的电脑 / 控制面板 /
  关闭计算机），蓝色页眉与页脚。
- **默认进入桌面**：开机直接进入图形桌面，`Esc` 返回命令行，`ui` 可再次进入。
- **渲染优化**：脏标记 + 30fps 上限的合成器重绘，指针移动与时钟秒针按需刷新。
## 3.5 新增：软件兼容层 + Breeze 浏览器

- **软件兼容层**：新增 ELF32 加载器，可加载运行外部编译的静态可执行文件。
  程序链接到 32 MiB，通过 `int 0x80` 调用内核服务：
  `1 write(buf,len)`、`2 exit(code)`、`3 clear()`、`4 ticks()`。
- **示例程序**：`hello.elf`（打印问候）与 `demo.elf`（ASCII 横幅 + 时钟 ticks），
  用 `progs` 查看列表，用 `run hello` / `run demo` 运行。
- **Breeze 浏览器**：新应用，渲染本地 Breeze Markup 页面（标题 / 段落 / 列表 / 分隔线 /
  链接），带地址栏、Back / Fwd / Home 导航与可点击链接；`F7` 或开始菜单打开。
- 内置页面：`breeze://home`、`breeze://about`、`breeze://programs`、`breeze://compat`。
- 构建脚本新增程序编译步骤（clang 交叉编译 → ELF，再作为资源嵌入内核）。
## 4.0 新增：Windows 7（Aero）风格桌面

- **Aero 玻璃窗口**：浅色渐变玻璃标题栏、深色标题文字、圆角 9px、外发光边框、
  悬停高亮的 Aero 标题按钮（最小化 / 最大化 / 红色关闭）。
- **Aero 超级任务栏**：40px 玻璃任务栏、圆形开始球（白色云朵徽标）、
  运行程序图标按钮与活动指示条、通知区域（喇叭 / 网络 / 时钟）。
- **Windows 7 开始菜单**：玻璃面板、圆角头像、程序列表与常用位置两栏、
  搜索框与红色电源按钮（Shut down）。
- **Aero 壁纸**：抽象蓝色 + 光带 + 底部绿色薄雾的程序化壁纸。
- 应用窗口同步换成 Aero 浅色标题与控制按钮。
## 5.0 新增：可切换主题系统 + 手绘图标

- **主题系统**：Windows 7 Aero / Windows 10 扁平 / Windows 11 圆角，三套主题可实时切换
  （`F8` = Win7、`F9` = Win10、`F11` = Win11，或命令行 `theme <名称>`）。
- **Windows 10 风格**：扁平白色标题栏、深色任务栏、深蓝光束壁纸。
- **Windows 11 风格**：圆角浅色窗口、居中任务栏、Bloom 壁纸、圆角开始菜单（应用网格 +
  搜索框 + 电源按钮），并设为默认主题。
- **手绘图标**：电脑、记事本、画图、时钟、计算器、系统信息、终端、浏览器、设置全套
  32×32 图标，桌面、任务栏与开始菜单统一使用。
- 命令行 `theme` 命令显示/切换当前主题。
## 6.0 新增：PE32 + Win32 兼容层

- **PE32 加载器**：解析 DOS/PE 头、节表与导入表，把 Windows `.exe` 装载到 32 MiB
  并按导入名字解析到内核 shim。
- **kernel32 子集**：`ExitProcess`、`GetStdHandle`、`WriteFile`、`WriteConsoleA`、
  `GetTickCount`、`Sleep`、`GetCommandLineA`。
- **扩展 int 0x80**：新增 `open/read/write/close`（RAMFS 文件 I/O）、`sleep`、
  `time`、`sysinfo`。
- **新示例程序**：`fileio.elf`（文件读写）、`winhello.exe`（LLVM 工具链编译的
  真实 PE32，调用 kernel32 导入）。
- `run` 命令自动识别 ELF32 / PE32 格式。
## 7.0 新增：Win32 GUI 兼容层

- **user32/gdi32 子集**：RegisterClassA、CreateWindowExA、ShowWindow、GetMessageA、
  DispatchMessageA、MessageBoxA、BeginPaint/EndPaint、TextOutA。
- **Win32 GUI 窗口**：PE32 程序创建的窗口由内核 GDI shim 绘制，成为桌面中的真实窗口；
  `winguess.exe` 演示完整流程（创建窗口 → 消息循环 → GDI 文本渲染）。
- **kernel32 扩展**：CreateFileA / ReadFile / CloseHandle（RAMFS 文件）、
  VirtualAlloc / VirtualFree、GetVersion、GetLastError、SetLastError、
  GetModuleHandleA、LoadLibraryA、GetProcAddress、SetConsoleTitleA、OutputDebugStringA。
- `run winguess` 启动 Win32 窗口演示，Esc 关闭并回到命令行。
## 8.0 新增：文件资源管理器

- **File Explorer**（`F12` 或开始菜单打开）：工具栏（New / Delete / Open / Refresh）、
  地址栏（This PC > RAMFS）、快速访问侧栏、文件列表（名称 / 大小）、文本预览面板、
  状态栏（文件数 / 已用字节）。
- **RAMFS 枚举 API**：`ramfs::name_at` / `size_at`，资源管理器可列出所有文件。
- **内置示例文件**：`readme.txt`、`notes.txt`、`about.txt`，开机自动放入 RAMFS。
- 桌面新增 Files 图标，任务栏与 Win11 开始菜单同步加入。
## 9.0 新增：网络栈（PCI + e1000 + ARP/IPv4/ICMP）

- **PCI 枚举**：配置空间访问、设备定位、启用内存解码与总线主控 DMA。
- **Intel e1000 网卡驱动**：MMIO 寄存器、DMA 收发描述符环、MAC 读取、链路重置。
- **网络协议**：ARP（请求 / 应答 / 缓存）、IPv4 与 ICMP 回显（ping）。
- **命令行工具**：`net`（MAC / IP / 网关）、`ping <ipv4>`（3 次探测 + 往返时间）。
- QEMU 与 VMware 均启用 e1000 网卡；静态地址 `10.0.2.15`（QEMU 用户网络）。
- 下一步：UDP + DNS + TCP + HTTP GET，让 Breeze 浏览器加载真实网页。
## 10.0 新增：UDP / DNS / TCP / HTTP + 浏览器联网

- **UDP**：端口分发与伪首部校验和。
- **DNS**：A 记录查询（`nslookup example.com`）。
- **TCP 客户端**：三次握手、序列号跟踪、数据 ACK、FIN 关闭。
- **HTTP/1.0 GET**：`http <host[:port]> [path]`，状态行 + 正文预览，正文保存到 RAMFS。
- **Breeze 浏览器联网**：地址栏输入 `http://host[:port]/path` 即可拉取真实页面，
  自动去除 HTML 标签并渲染文本，地址栏显示完整 URL。
- 测试新增：主机本地 HTTP 服务 → 客户机（10.0.2.2:8000）拉取，验证状态行与正文。
## 11.0 新增：真实第三方程序 —— 嵌入式 Lua 5.4

- **移植 Lua 5.4.6**（官方源码，27 个翻译单元），作为兼容程序嵌入内核，
  用 `run lua` 启动。
- **自研 mini libc**：malloc/free/realloc（静态 6 MiB 堆）、mem*/str*、printf 系列
  （含 `%d/%u/%x/%s/%c/%f/%e/%g`）、strtod/strtol、math 库（sqrt/pow/exp/log/三角函数）、
  setjmp/longjmp（汇编）、time/clock、FILE 基础层、signal 与 locale 桩。
- Lua 脚本实测：字符串、表、排序、数值（pi、sqrt(2)、2^10）、循环、
  `pcall`/`error` 异常处理全部正常。
- 构建脚本自动编译并链接 Lua → ELF32 → 嵌入 ISO，全程离线可复现。
## 12.0 新增：Win32 真正的消息循环

- **协作式消息泵**：`GetMessageA` 现在在桌面合成器中泵帧并等待输入，
  窗口在程序运行期间持续渲染与实时刷新。
- **消息投递**：键盘输入以 `WM_KEYDOWN` 投递给程序；`Esc` 产生 `WM_CLOSE`。
- **GDI 重绘**：`BeginPaint` / `TextOutA` / `EndPaint` 组成重绘流程，
  程序每次按键后重画内容（窗口标题使用 Win32 程序自己的窗口名）。
- **示例程序 `winguess2.exe`**：标准 `while (GetMessageA(...))` 消息循环，
  显示按键计数与最后按键，Esc 关闭（`run winguess2`）。
## 亮点

- **自研引导链**：2048 字节 stage 1 负责 E820 内存探测、从 CD 读取内核（INT 13h/AH=42h）、打开 A20 并切换到 32 位保护模式；随后在 0x100000 以 freestanding C++20 运行。
- **VBE 图形**：自动协商 32/24 bpp 线性帧缓冲（QEMU 800x600x32、VMware 1280x960x32），失败时回退 VGA 文本模式。
- **位图字体终端**：8x16 点阵字体、16 色调色板、滚动与文本光标，帧缓冲与 COM1 串口同步输出，便于自动化测试。
- **BMP 图片渲染**：内置 24/32 bpp BMP 解码器，`logo` 命令把内嵌启动图放大 2 倍居中显示。
- **PS/2 鼠标**：i8042 + IRQ12 三字节数据流，软件指针保存/恢复背景像素，`mode` 可查看坐标。
- **内存管理**：4 MiB 大页恒等映射（PSE）、first-fit 内核堆、16 槽 RAM 文件系统。
- **ACPI 关机**：解析 RSDP/RSDT/FADT/DSDT 的 `_S5` 参数，`poweroff` 让实机/虚拟机真正断电。
- **可测试交付**：`test.ps1` 通过 QEMU 监视器注入键盘与鼠标，完成 24 项断言并验证关机；`package.ps1` 产出 VMware 便携 ZIP。

## 内置命令（23 条）

`help about banner logo mode clear echo ls cat write touch rm sysinfo mem uptime ticks cpuid time sleep beep reboot poweroff halt`

## 系统要求

- 任何支持 **BIOS/CSM 光盘启动** 的 PC 或虚拟机（UEFI-only 需开启 CSM）。
- 内存建议 64 MB 以上；QEMU/VMware 使用 128 MB 即可。
- 虚拟机固件类型必须设为 **BIOS**。

## 运行方式

```powershell
# QEMU 窗口
powershell -ExecutionPolicy Bypass -File scripts\run.ps1

# 自动化测试
powershell -ExecutionPolicy Bypass -File scripts\test.ps1

# VMware（双击 vmware\Breeze-OS.vmx 或）
powershell -ExecutionPolicy Bypass -File scripts\vmware.ps1
```

## 已知限制

- 仅 BIOS 引导，未实现 UEFI 引导项。
- 分页为 4 MiB 大页恒等映射，无按页权限隔离与进程地址空间。
- 单任务、无调度器与用户态；RAMFS 仅存在于内存。
- 鼠标仅支持 PS/2 设备；键盘仅支持 scancode set 1。
- 图形界面目前是图形终端 + 图片渲染，窗口系统与内置 GUI 应用尚未实现（规划中）。

## 校验

发布目录中的 `SHA256SUMS.txt` 记录 ISO、VMware 包与文档的 SHA-256，可用以下命令核对：

```powershell
Get-FileHash .\Breeze-OS-12.0.iso -Algorithm SHA256
```
