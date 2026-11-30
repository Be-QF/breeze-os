# Breeze OS 12.0

**一个用 C++ 编写的微型 x86 操作系统**（12.0：Win32 消息循环）：自带 16 位引导扇区，不用 GRUB，`scripts/build.ps1` 一条命令编译内核并打包成可启动的 ISO 光盘镜像，可在 VSCode 里构建、运行、调试和自动化测试。

![Breeze OS 运行截图](docs/screenshot.png)

| 项目 | 说明 |
| --- | --- |
| 版本 | 12.0（三主题桌面 + 文件管理器 + Win32 消息循环 + 网络 + Lua 5.4） |
| 内核 | freestanding C++20，32 位保护模式，无标准库（约 300 KB，含内嵌位图） |
| 显示 | VBE 线性帧缓冲（QEMU 800x600x32 / VMware 1280x960x32）+ 8x16 位图字体 |
| 输入 | PS/2 键盘 + PS/2 鼠标（IRQ12）+ 软件鼠标指针 |
| 内存 | 4 MiB 分页 + first-fit 内核堆，RAM 文件系统 |
| 引导 | 自定义 2048 字节 stage 1，El Torito 无仿真 CD 启动 |
| 镜像 | ISO 9660 + El Torito，`dist/breeze.iso`（约 352 KB） |
| 运行 | QEMU、VMware Workstation（BIOS 固件），或任何支持 BIOS(CSM) 光盘启动的虚拟机/真机 |

![Breeze OS XP 桌面](docs/desktop.png)

![开始菜单](docs/start-menu.png)

---

## 0. 1.0 发布产物

运行 `scripts\release.ps1` 会把最终交付物整理到 `release\` 目录：

| 文件 | 说明 |
| --- | --- |
| `Breeze-OS-12.0.iso` | 可启动光盘镜像（ISO 9660 + El Torito） |
| `Breeze-OS-12.0-vmware.zip` | VMware 便携包（ISO + vmx + 中文说明） |
| `RELEASE-NOTES.md` | 发布说明与已知限制 |
| `README.md` | 本文档 |
| `SHA256SUMS.txt` | 上述文件的 SHA-256 校验和 |

```powershell
powershell -ExecutionPolicy Bypass -File scripts\release.ps1
```

也可以直接使用仓库内的 `dist\breeze.iso`。

### 发布到 GitHub

仓库、CI 与发布脚本已准备好，只差一次 GitHub 登录（凭据只写入本机 `gh` 配置，不经过本项目）：

```powershell
winget install GitHub.cli                                    # 已安装可跳过
gh auth login --hostname github.com --git-protocol https --web

powershell -ExecutionPolicy Bypass -File scripts\publish.ps1
```

`publish.ps1` 会依次：初始化 git 仓库并提交 → 创建 `<你的账号>/breeze-os` 仓库 → 推送分支与 `v1.0` 标签 → 调用 `gh release create` 上传 ISO、VMware 包、`SHA256SUMS.txt` 与发布说明。

推送标签后，`.github/workflows/release.yml` 也会在 GitHub Actions（windows-latest + LLVM + Python）上重新构建并发布：

```text
https://github.com/<账号>/breeze-os/releases/tag/v3.0
```

## 0. Windows 7 / 10 / 11 主题桌面

开机默认进入 **Windows 11 风格**桌面；`F8` / `F9` / `F11` 或 `theme win7|win10|win11`
可实时切换 Windows 7 / 10 / 11 主题。按 `Esc` 返回命令行，输入 `ui` 可再次进入。

| 能力 | 说明 |
| --- | --- |
| 桌面 | 程序化 Aero 壁纸（蓝色光带 + 绿色薄雾）、8 个程序图标 |
| 任务栏 | 玻璃超级任务栏、圆形开始球（云朵徽标）、程序按钮、通知区域时钟 |
| 开始菜单 | Win7 玻璃面板：左程序列表 / 右常用位置 / 搜索框 / 电源按钮 |
| 窗口 | Aero 玻璃标题栏、圆角、外发光、最小化 / 最大化 / 关闭、Z 序、拖动 |
| 快捷键 | `F1` 记事本、`F2` 画图、`F3` 时钟、`F4` 计算器、`F5` 系统信息、`F6` 终端 |
| 应用 | 时钟、记事本（键盘输入）、画图（鼠标作画）、计算器、系统信息、终端、我的电脑 |

![记事本](docs/notepad.png)

![画图](docs/paint.png)

桌面徽标使用项目自有的**空心云朵标识**（`assets/cloud.bmp`，由
`下载/生成黑色空心云头像 (1).png` 裁切生成），开始按钮与开始菜单头像均显示该标识，
不使用任何第三方操作系统的图标。

窗口系统由 `kernel/desktop.cpp` 实现（合成器 + 窗口管理 + 任务栏 + 开始菜单），
`kernel/apps.cpp` 实现各应用的内容绘制与输入处理，`kernel/draw.cpp` 提供离屏
双缓冲绘制原语（矩形、线、文字、3D 凹凸边、指针合成），`kernel/font8x16.h`
提供位图字体。`windump` 命令可打印当前窗口管理器状态。

## 0.6 文件资源管理器

`F12` 打开 **File Explorer**：左侧快速访问，右侧 RAMFS 文件列表（名称 / 大小），
底部文本预览与状态栏；工具栏支持 New / Delete / Open / Refresh。

![文件资源管理器](docs/files.png)

## 0.5 软件兼容层与 Breeze 浏览器

### 软件兼容：运行外部编译的程序

内核内置 **ELF32 加载器**，可以加载并运行用 clang 交叉编译的静态可执行文件
（链接地址 32 MiB，`int 0x80` 系统调用）。系统调用表：

| 调用号 | 功能 | 参数 |
| --- | --- | --- |
| 1 | `write(buffer, length)` | 输出到屏幕与 COM1 |
| 2 | `exit(code)` | 结束程序并返回 shell |
| 3 | `clear()` | 清屏 |
| 4 | `ticks()` | 返回 PIT 计时（100 Hz） |
| 5/6/7/8 | `open/read/write/close` | RAMFS 文件 I/O |
| 9/10/11 | `sleep/time/sysinfo` | 休眠、CMOS 时间、系统信息 |

```text
breeze> progs
breeze> run hello
[compat] loading hello.elf (4956 bytes)
[hello] Hello from an ELF program running on Breeze OS!
[compat] hello exited with code 0
breeze> run demo
```

![兼容层运行结果](docs/compat.png)

> **PE32（Windows .exe）支持**：`run winhello` 装载控制台 PE32，`run winguess`
> 装载 Win32 GUI 程序：user32/gdi32 导入被解析到内核 shim，窗口由桌面渲染。

![Win32 GUI 兼容窗口](docs/win32-gui.png)

示例程序源码在 `tools/programs/`（`hello.c`、`demo.c`、`fileio.c`、`winhello.c`），
由 `scripts/build.ps1` 自动交叉编译（ELF 与 PE32）并作为资源嵌入内核。

### Breeze 浏览器

`F7` 或开始菜单打开。渲染本地 Breeze Markup 页面（`#` 标题、`##` 小标题、
`*` 列表、`!` 分隔线、`@url|文字` 链接），带地址栏与 Back / Fwd / Home 导航。

| 页面 | 内容 |
| --- | --- |
| `breeze://home` | 浏览器首页与链接 |
| `breeze://about` | 系统信息 |
| `breeze://programs` | 内置 ELF 程序说明 |
| `breeze://compat` | 兼容层与系统调用说明 |

![Breeze 浏览器](docs/browser.png)

![浏览器导航](docs/browser-nav.png)

浏览器还支持在地址栏用**键盘输入**页面名后回车跳转（例如输入 `gallery`），
并能渲染内核内置的 BMP 图片（云朵徽标与启动画面）：

![浏览器图片渲染](docs/browser-gallery.png)

> 关于「兼容 Edge / Chrome」等大型软件，请阅读
> [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md)：Breeze 采用分层兼容策略
> （当前为 ELF32 + int 0x80；下一步是 PE32 加载器与 kernel32 子集）。

## 0.7 网络栈

内核内置 **Intel e1000** 驱动（QEMU / VMware 通用）与最小 IPv4 协议栈：

- PCI 枚举 + MMIO + DMA 收发描述符环（Intel e1000）
- ARP 请求/应答与网关缓存
- IPv4 + ICMP 回显（`ping`）
- UDP + DNS 解析（`nslookup`）
- TCP 客户端：三次握手、数据收发、ACK/FIN 处理
- HTTP/1.0 GET 客户端（`http <host[:port]> [path]`），可把响应保存到 RAMFS
- **Breeze 浏览器可直接打开 `http://` 网页**（地址栏输入 URL 回车即可）

```text
breeze> net
network: Intel e1000
  MAC     : 52:54:00:12:34:56
  IP      : 10.0.2.15
  gateway : 10.0.2.2
breeze> ping 10.0.2.2
PING 10.0.2.2
  reply from 10.0.2.2: seq=1 time=10 ms
  ...
```

![网络 ping](docs/net.png)

![浏览器加载真实 HTTP 页面](docs/browser-http.png)

## 0.8 嵌入式 Lua 5.4

内核内置完整 **Lua 5.4.6** 解释器（官方源码编译为兼容 ELF32 程序），
配套一个自研 mini libc（malloc、printf、math、setjmp/longjmp、time 等）。

```text
breeze> run lua
Hello from Lua 5.4 on Breeze OS!
sum = 31
sorted = 1,1,2,3,4,5,6,9
pi = 3.1415926535898
sqrt(2) = 1.4142135623731
2^10 = 1024.0
count 1
count 2
count 3
pcall ok = false, err = ...:12: caught an error
Breeze + Lua = ready
```

![Lua 5.4 在 Breeze 上运行](docs/lua.png)

## 0.9 Win32 消息循环

`run winguess2` 运行一个真正的 Win32 窗口程序：它进入
`while (GetMessageA(...))` 消息循环，窗口在运行期间持续渲染；
每次按键收到 `WM_KEYDOWN` 并重绘（计数 + 最后按键），`Esc` 产生 `WM_CLOSE` 退出。

![Win32 消息循环窗口](docs/w32loop.png)

## 1. 环境要求

| 组件 | 用途 | 获取方式 |
| --- | --- | --- |
| PowerShell 5.1+ | 构建脚本 | Windows 自带 |
| LLVM（`clang++` / `ld.lld` / `llvm-objcopy`） | 编译并链接 i686 ELF | `winget install LLVM.LLVM`，或运行 `scripts/get-toolchain.ps1` |
| Python 3 | 生成 ISO 镜像 | `winget install Python.Python.3.12` |
| QEMU（`qemu-system-i386`） | 运行 / 测试 | `winget install SoftwareFreedomConservancy.QEMU` |
| VSCode（可选） | 编辑 / 任务 / 调试 | 推荐插件 `ms-vscode.cpptools`、`vadimcn.vscode-lldb` |

构建脚本会依次在 `%BREEZE_LLVM%` → `tools\llvm-mingw-*\bin` → `C:\Program Files\LLVM\bin` → `PATH` 中查找工具链；QEMU 依次在 `%BREEZE_QEMU%` → `PATH` → `C:\Program Files\qemu\` 中查找。

> 没有系统级编译器时，执行 `scripts/get-toolchain.ps1` 会把便携版 llvm-mingw 下载到 `tools\`（约 190 MB，已加入 `.gitignore`），无需管理员权限。

## 2. 快速开始

```powershell
cd breeze-os

# 1) 编译内核 + 打包 ISO  ->  dist\breeze.iso
powershell -ExecutionPolicy Bypass -File scripts\build.ps1

# 2) 在 QEMU 窗口里启动（串口同时输出到当前终端）
powershell -ExecutionPolicy Bypass -File scripts\run.ps1

# 3) 无窗口自动化测试：启动、注入键盘、检查文件系统/系统信息/ACPI 关机
powershell -ExecutionPolicy Bypass -File scripts\test.ps1
```

`test.ps1` 会真实地通过 QEMU 监视器发送按键，完成 24 项检查，最后用 `poweroff` 让 QEMU 进程退出：

```text
PASS  video framebuffer / mouse initialized / paging / heap / ramfs / acpi
PASS  help / write / cat / ls / sysinfo / mode
PASS  poweroff message
PASS  acpi poweroff (QEMU exited)
Breeze smoke test: PASS
```

其他脚本：

| 命令 | 作用 |
| --- | --- |
| `scripts\build.ps1 -Clean` | 删除 `build\` 与 `dist\` |
| `scripts\run.ps1 -Headless` | 无窗口运行，串口输出到终端 |
| `scripts\run.ps1 -Debug` | 暂停启动并在 `:1234` 开 gdb stub |
| `scripts\test.ps1 -SkipBuild` | 复用已有 ISO 只跑测试 |
| `scripts\vmware.ps1` | 在 VMware 中启动（`-Headless` 无窗口，`-Stop` 关机） |
| `scripts\package.ps1` | 打包 VMware 便携 ZIP（ISO + vmx + 说明） |
| `scripts\release.ps1` | 生成 `release\`：ISO、VMware 包、发布说明、校验和 |
| `scripts\publish.ps1` | 用 `gh` 创建仓库、推送 `v1.0` 标签并发布 Release（需先 `gh auth login`） |
| `scripts\screenshot.ps1` | 启动、执行命令并保存 VGA 截图到 `docs\screenshot.png` |
| `scripts\stop-qemu.ps1` | 结束本项目启动的 QEMU 进程 |

## 3. 在 VSCode 中使用

打开 `breeze-os` 文件夹后：

- `Ctrl+Shift+B`：**breeze: build ISO**（默认构建任务）
- 命令面板 → `Tasks: Run Task`：
  - `breeze: run in QEMU` —— 先构建再弹窗运行
  - `breeze: smoke test (headless)` —— 自动化测试
  - `breeze: screenshot (headless)` —— 生成截图
  - `breeze: clean` / `breeze: stop QEMU`
- `F5`：**Breeze OS (QEMU + lldb)** —— 先启动暂停的 QEMU（`-S -gdb tcp::1234`），再由 CodeLLDB 连接 `build/breeze.elf`，可对内核下断点单步调试；调试结束会自动关闭 QEMU。

手动调试（已安装 gdb 时）：

```powershell
powershell -File scripts\run.ps1 -Debug
gdb build\breeze.elf -ex "target remote 127.0.0.1:1234"
```

`-g` 编译的 ELF 带 DWARF 调试信息，链接脚本里的 `0x100000` 即内核加载地址。

## 4. 在 VMware 中使用

项目自带 VMware 虚拟机定义 [`vmware/Breeze-OS.vmx`](vmware/Breeze-OS.vmx)：**BIOS 固件**、128 MB 内存、直接挂载 `dist/breeze.iso` 从 CD 启动、COM1 写入 `vmware/vmware-serial.log`。

```powershell
# 图形窗口启动（会打开 VMware 窗口）
powershell -ExecutionPolicy Bypass -File scripts\vmware.ps1

# 无窗口启动，稍后查看串口日志
powershell -ExecutionPolicy Bypass -File scripts\vmware.ps1 -Headless
Get-Content vmware\vmware-serial.log

# 关闭虚拟机
powershell -ExecutionPolicy Bypass -File scripts\vmware.ps1 -Stop
```

也可以直接双击 `vmware\Breeze-OS.vmx`，VMware Workstation/Player 会识别并打开。

**使用自己的 VMware 虚拟机时**：

1. 虚拟机设置 → 选项 → 高级 → 固件类型选 **BIOS**（不要选 UEFI）；
2. 硬件 → CD/DVD → 使用 ISO 映像文件，指向 `dist\breeze.iso`，勾选“启动时连接”；
3. 若从硬盘引导，启动时进 BIOS 把 CD-ROM 调到第一启动项，或按 ESC 手动选择 CD。

> Breeze 的引导扇区是 **El Torito BIOS 引导**，没有 UEFI 引导项，因此虚拟机固件必须是 BIOS/CSM。
> 已在 VMware Workstation 26 上实测：显示模式为 **1280x960x32** 线性帧缓冲，图形字体、鼠标指针、`sysinfo` 与 ACPI 关机全部正常。

构建脚本在覆盖 ISO 前会检查文件占用；如果 VMware 正在运行，先执行 `scripts\vmware.ps1 -Stop`（或 QEMU 用 `scripts\stop-qemu.ps1`）再构建。

### 打包成便携 ZIP

把 ISO 和虚拟机定义打成一个压缩包，复制到任何装了 VMware 的机器即可使用：

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
# -> dist\Breeze-OS-12.0-vmware.zip
```

包内结构：

```text
Breeze-OS/
  breeze.iso          # 启动镜像，也可单独挂载到任意 BIOS 虚拟机
  Breeze-OS.vmx       # 双击即用（BIOS 固件、CD 启动、串口日志）
  QUICKSTART-zh.txt   # 中文使用说明
```

已实测：解压后直接启动该 vmx，串口输出到 `breeze>`，与在仓库内启动一致。

## 5. 目录结构

```text
breeze-os/
├─ arch/x86/
│  ├─ boot.asm          16 位 stage 1：E820、INT13h 读内核、A20、进保护模式
│  ├─ entry.S           内核入口：清 .bss、设栈、调用 kmain
│  ├─ isr.S             48 个异常/IRQ 桩 + 公共分派
│  └─ gdt_flush.S       重新加载段寄存器
├─ kernel/
│  ├─ linker.ld         内核链接脚本（加载地址 0x100000）
│  ├─ main.cpp          kmain：子系统初始化顺序
│  ├─ fb.cpp/.h         VBE 帧缓冲、8x16 字体终端、BMP 解码、软件鼠标
│  ├─ font8x16.h        生成的 8x16 ASCII 点阵字体
│  ├─ console.cpp/.h    帧缓冲/文本 + 串口统一输出、printf 实现
│  ├─ vga.cpp/.h        80x25 文本模式（无 VBE 时的回退路径）
│  ├─ serial.cpp/.h     COM1 115200 8N1
│  ├─ mouse.cpp/.h      PS/2 鼠标（IRQ12 数据流、三字节包解析）
│  ├─ gdt.cpp / idt.cpp / pic.cpp / timer.cpp / keyboard.cpp
│  ├─ memory.cpp        BIOS E820 内存映射
│  ├─ paging.cpp        4 MiB 大页恒等映射（PSE），打开 CR0.PG
│  ├─ heap.cpp          first-fit 内核堆（分配/释放/合并/统计）
│  ├─ ramfs.cpp         16 槽 RAM 文件系统（内容存放在堆上）
│  ├─ acpi.cpp          扫描 RSDP/RSDT/FADT/DSDT，ACPI S5 关机
│  ├─ cpu.cpp           CPUID 厂商/型号/特性
│  ├─ shell.cpp         命令行、历史、行编辑、23 条命令
│  ├─ string.cpp/.h     memcpy/strlen/... 与字符串工具
│  ├─ io.h              in/out、cli/sti/hlt、cpuid、reboot
│  └─ types.h
├─ assets/breeze.bmp    内嵌的启动位图（链接进内核 .data）
├─ tools/mkiso.py       ISO 9660 + El Torito 镜像生成器（含自校验）
├─ tools/make_assets.py 生成字体与位图（Pillow，仅素材变更时运行）
├─ scripts/             build / run / test / screenshot / vmware / toolchain
├─ vmware/Breeze-OS.vmx VMware 虚拟机定义（BIOS 固件 + CD 启动 + 串口日志）
├─ .vscode/             tasks.json、launch.json、c_cpp_properties.json
├─ docs/                运行截图、VMware 快速说明
├─ build/               中间产物（git 忽略）
├─ dist/breeze.iso      最终镜像
└─ dist/Breeze-OS-12.0-vmware.zip  VMware 便携包（packaging 脚本生成）
```

## 6. 启动流程

```text
BIOS (SeaBIOS / 任何 El Torito BIOS)
  │  读 ISO 的 Boot Record Volume Descriptor → Boot Catalog
  │  把 2048 字节引导镜像装到 0x7C00 并跳转
  ▼
stage 1 (arch/x86/boot.asm, 实模式)
  ├─ 初始化 COM1，向屏幕+串口打印 "Breeze: booting from CD..."
  ├─ INT 15h/E820 取内存映射 → 0x0500（计数）+ 0x0508（条目）
  ├─ INT 13h/AH=42h 按 31 扇区/次从 CD 读内核到 0x10000
  ├─ INT 10h/4F01+4F02 尝试 VBE 32/24 bpp 线性帧缓冲（0x143/0x118/0x142/…）
  │   成功时把 framebuffer/pitch/分辨率/bpp 写入 0x2000，失败则保持文本模式
  ├─ 打开 A20，加载 GDT，CR0.PE=1
  ▼
保护模式 stub
  ├─ rep movsl 把内核从 0x10000 搬到 0x100000
  └─ jmp 0x100000
  ▼
C++ 内核 entry.S → kmain()
  ├─ console（VBE 帧缓冲 + 位图字体，自动回退 VGA 文本）/ GDT / IDT+PIC / PIT(100Hz)
  ├─ PS2 键盘、PS2 鼠标（IRQ12）、E820
  ├─ paging（4 GiB 恒等映射）→ heap（2 MiB 起 8 MiB）→ ramfs → ACPI 表
  ├─ CPUID 信息、sti
  └─ shell：breeze> 提示符
```

内核通过「BIOS 串口 → 内核串口」双阶段输出，所以 `test.ps1` 能从第一行开始断言。

## 7. 内核子系统

![sysinfo 命令输出](docs/sysinfo.png)

- **分页（`paging.cpp`）**：用 PSE 4 MiB 页把整个 32 位地址空间恒等映射，内核与 BIOS/ACPI 表（通常在 RAM 顶部）都可直接访问。开启 `CR4.PSE` 后置 `CR0.PG`。
- **内核堆（`heap.cpp`）**：默认从 `0x00200000` 起、8 MiB，链表式 first-fit，支持切分与相邻块合并；初始化时会用 E820 校验该区域可用，否则自动挑选其他可用区。`sysinfo` 显示占用、空闲与块数。
- **RAM 文件系统（`ramfs.cpp`）**：16 个文件槽，文件内容通过 `heap::alloc` 增长，`rm` 会归还内存；`ls/cat/write/touch/rm` 操作它。
- **ACPI（`acpi.cpp`）**：扫描 EBDA / `0xE0000` 找 RSDP，解析 RSDT→FADT→DSDT 中的 `_S5` 包得到 `SLP_TYP`，写 PM1a_CNT 的 `SLP_EN` 实现真正关机；找不到表时回退到 QEMU/Bochs 的 `0x604` 端口。`reboot` 优先使用 FADT 的 RESET_REG。
- **图形（`fb.cpp`）**：解析 stage 1 留下的 VBE 头，支持 24/32 bpp 线性帧缓冲；自带 8x16 ASCII 点阵字体（95 个字形）实现帧缓冲终端，颜色/滚动/光标与串口同步。BMP 解码器支持 24/32 bpp 未压缩位图，`logo` 命令会把内嵌图片放大 2 倍居中显示。
- **鼠标（`mouse.cpp` + `fb.cpp`）**：i8042 辅助端口 + IRQ12 三字节数据包，软件指针保存/恢复背景像素，与文本输出互不撕裂；`mode` 命令可查看当前指针坐标。
- **Shell（`shell.cpp`）**：16 条历史、↑/↓ 翻历史、←/→ 移动光标、Home/End、Delete、退格，帧缓冲与串口同步回显。

## 8. ISO 布局

| LBA | 内容 |
| --- | --- |
| 0–15 | 系统区（全零，供 BIOS 使用） |
| 16 | 主卷描述符（PVD） |
| 17 | El Torito 引导记录卷描述符 |
| 18 | 卷描述符集结束符 |
| 19 | 引导目录（校验和 + 无仿真启动项） |
| 20 | 2048 字节引导镜像（stage 1） |
| 21… | `KERNEL.BIN` 内核裸二进制（当前约 147 个扇区，内含位图素材） |
| … | `README.TXT`、L/M 路径表、根目录 |

`tools/mkiso.py` 在写入镜像前会把内核 LBA、扇区数、字节数补丁进引导镜像末尾（偏移 `0x7E0`，魔数 `0xB002B002`），并在生成后重新解析镜像校验 PVD、El Torito 校验和、根目录项。

## 9. Shell 命令

| 命令 | 说明 |
| --- | --- |
| `help` | 命令列表与分组 |
| `about` | 版本与构建信息 + ASCII logo |
| `banner` | 只打印 logo |
| `logo` | 在帧缓冲上绘制内嵌 BMP 启动图（按任意键返回） |
| `mode` | 显示分辨率 / pitch / 帧缓冲地址 / 光标坐标 |
| `ui` | 进入图形桌面 |
| `progs` | 列出内置 ELF32 程序 |
| `run <名称>` | 运行兼容程序（hello / demo / fileio / winhello / winguess / winguess2 / lua） |
| `windump` | 打印窗口管理器状态 |
| `net` | 显示网卡 MAC / IP / 网关 |
| `ping <ip>` | ICMP 回显测试 |
| `nslookup <host>` | DNS 解析 |
| `http <host[:port]> [path]` | HTTP GET，响应正文保存为 `download.txt` |
| `clear` | 清屏 |
| `echo <text>` | 回显参数 |
| `ls` | 列出 RAM 文件系统中的文件 |
| `cat <file>` | 打印文件内容 |
| `write <file> <text>` | 创建或覆盖文件 |
| `touch <file>` | 创建空文件 |
| `rm <file>` | 删除文件 |
| `sysinfo` | 分页 / 堆 / RAMFS / ACPI / 运行时间 |
| `mem` | 打印 E820 内存表与可用内存 |
| `uptime` | 开机秒数与 100 Hz 计数值 |
| `ticks` | 原始定时器中断计数 |
| `cpuid` | CPU 厂商、特性、型号字符串 |
| `time` | 读 CMOS RTC |
| `sleep <ms>` | 等待指定毫秒 |
| `beep` | PC 喇叭蜂鸣 |
| `reboot` | 复位（优先 ACPI RESET_REG） |
| `poweroff` | ACPI S5 关机 |
| `halt` | 停机（`cli; hlt`） |

示例：

```text
breeze> write note hello breeze
note: 12 byte(s) written
breeze> cat note
hello breeze
breeze> sysinfo
Breeze OS 1.0
  paging : on, 4096 MB identity mapped
  heap   : 8192 KB at 0x00200000, used 32 B, free 8388560 B, 2 blocks
  ramfs  : 1 file(s), 12 byte(s)
  video  : 800x600 framebuffer, pointer (540, 370)
  acpi   : tables parsed
breeze> mode
video  : 800x600 x32, pitch 3200, framebuffer 0xfd000000
grid   : 100 columns x 37 rows, 8x16 bitmap font
pointer: (540, 370)
```

## 10. 扩展指南

**加一条命令**（`kernel/shell.cpp`）：

```cpp
void cmd_hello(char* args) {
    console::printf("hello, %s\n", *args ? args : "world");
}
// 在 kCommands[] 里加一行：
{"hello", "say hello", cmd_hello},
```

**加一个新的 .cpp 模块**：直接放进 `kernel/`，`build.ps1` 会自动发现 `kernel/*.cpp` 并编译，无需改构建脚本。

**使用堆**：

```cpp
void* block = heap::alloc(256);   // 16 字节对齐
heap::free(block);
```

**改字体/启动图**：编辑 `tools/make_assets.py` 后运行 `python tools\make_assets.py --root . --version 1.0`，它会重新生成 `kernel/font8x16.h` 与 `assets/breeze.bmp`；构建脚本会把位图转成 ELF 目标链接进内核（符号 `_binary_breeze_bmp_start`）。

**改内核加载地址**：同步修改 `kernel/linker.ld` 的 `. = 0x100000`、`arch/x86/boot.asm` 中 `pm32` 的拷贝目标与跳转地址。

**改镜像大小/新增文件**：在 `tools/mkiso.py` 的 `build()` 里按 `*_lba` 变量分配扇区，并在根目录记录中登记；`verify()` 会兜底校验。

## 11. 版本记录

### 12.0

- Win32 协作式消息循环：GetMessageA 泵帧 + WM_KEYDOWN/WM_CLOSE 投递。
- winguess2.exe 示例（按键计数、重绘、Esc 关闭）。

### 11.0

- 移植真实第三方程序 **Lua 5.4.6**（官方源码）到 Breeze，`run lua` 启动。
- 自研迷你 libc：堆、字符串、printf（含浮点）、strtod、数学库、setjmp/longjmp、时间。

### 10.0

- UDP + DNS 解析、TCP 客户端（握手/收发/ACK/FIN）。
- HTTP/1.0 GET 客户端；`nslookup`、`http` 命令。
- Breeze 浏览器支持 `http://` 地址：拉取真实页面并渲染文本（自动去标签）。

### 9.0

- PCI 枚举 + Intel e1000 网卡驱动（MMIO、DMA 描述符环）。
- ARP / IPv4 / ICMP（ping）协议；`net`、`ping` 命令。
- QEMU/VMware 启用 e1000 网卡，静态地址 10.0.2.15。

### 8.0

- 新增 File Explorer（文件资源管理器）：RAMFS 列表、预览、新建、删除、刷新。
- RAMFS 枚举 API 与开机示例文件（readme.txt / notes.txt / about.txt）。
- 桌面图标、任务栏与开始菜单加入资源管理器。

### 7.0

- user32/gdi32 子集 + Win32 GUI 窗口示例 `winguess.exe`。
- kernel32 扩展：CreateFileA/ReadFile/CloseHandle、VirtualAlloc/VirtualFree、
  GetVersion/GetLastError/SetLastError/LoadLibraryA/GetProcAddress 等。

### 6.0

- PE32 加载器 + kernel32 子集（ExitProcess / WriteFile / GetStdHandle / GetTickCount /
  Sleep / GetCommandLineA）。
- `int 0x80` 扩展：文件 open/read/write/close（RAMFS）、sleep、time、sysinfo。
- 新示例程序 `fileio.elf`、`winhello.exe`；`run` 自动识别 ELF32/PE32。

### 5.0

- 三套可切换主题：Windows 7 Aero、Windows 10 扁平、Windows 11 圆角（默认）。
- 手绘 32×32 图标集（桌面 / 任务栏 / 开始菜单统一使用）。
- Win11 圆角居中任务栏与开始菜单（应用网格、搜索框、电源按钮）。
- `theme` 命令与 F8/F9/F11 热键；测试覆盖主题切换。

### 4.0

- 桌面升级为 **Windows 7（Aero）风格**：玻璃标题栏、圆角窗口、Aero 超级任务栏与开始球。
- Win7 开始菜单（玻璃面板、搜索框、电源按钮）与 Aero 壁纸。
- 应用窗口同步使用 Aero 浅色标题与控制按钮。

### 3.5

- 新增 **软件兼容层**：ELF32 加载器 + `int 0x80` 系统调用（write/exit/clear/ticks）。
- 新增示例程序 `hello.elf`、`demo.elf`，`progs` / `run` 命令，构建脚本自动交叉编译。
- 新增 **Breeze 浏览器**：Breeze Markup 渲染、地址栏、Back/Fwd/Home、可点击链接（`F7`）。

### 3.0

- 桌面升级为 **Windows XP（Luna）风格**：蓝色渐变标题栏、圆角窗口、XP 任务栏与两栏开始菜单。
- 程序化 Bliss 壁纸；开机默认进入图形桌面（`Esc` 返回命令行，`ui` 再次进入）。
- 合成器加入脏标记与 30fps 上限，指针/时钟按需重绘；内核堆移到 BSS 之后避免与光标缓冲重叠。

### 2.0

- 新增 **Windows 95 风格桌面**：青色桌面与图标、任务栏（开始按钮 / 窗口按钮 / 时钟）、开始菜单。
- 新增**窗口管理器**：3D 边框、渐变标题栏、关闭 / 最小化、Z 序、标题栏拖动。
- 新增**离屏双缓冲合成器**（`draw.cpp`）：矩形、直线、文字、凹凸边框与软件指针合成。
- 新增**内置应用**：时钟、记事本、画图、计算器、系统信息、终端、我的电脑。
- 新增 `ui` / `windump` 命令与 `F1`–`F6` 快捷键；`Esc` 返回命令行。
- `test.ps1` 扩展为 28 项断言，覆盖进入桌面、打开应用与退出桌面。

### 1.0

- **正式发布**：版本号统一为 1.0；`scripts\release.ps1` 产出 ISO、VMware 包、发布说明与 `SHA256SUMS.txt`。
- 修复 VBE 引导的两个问题：`PhysBasePtr` 只看低 16 位导致 `0xFD000000` 被误判、BIOS 调用可能破坏 `DS/ES`。
- QEMU 24 项自动断言全通过；VMware 实测 1280x960x32 图形启动、鼠标与 ACPI 关机正常。

### 0.3.0

- 新增 **VBE 图形模式**：stage 1 依次尝试 1024x768/800x600/640x480 的 32/24 bpp 线性帧缓冲，失败自动回退文本模式。
- 新增 **帧缓冲终端**：8x16 位图字体（95 字形）、16 色调色板、滚动、文本光标，仍与 COM1 串口同步输出。
- 新增 **BMP 图片渲染**：解析 24/32 bpp 未压缩 BMP，`assets/breeze.bmp` 链入内核，`logo` 命令居中放大显示。
- 新增 **PS/2 鼠标**：i8042 + IRQ12 三字节包、软件指针（保存/恢复背景），`mode` 显示指针坐标。
- `test.ps1` 扩展为 24 项断言，覆盖帧缓冲、鼠标、`mode` 命令。

### 0.2.0

- 新增 4 MiB 大页分页（PSE）与 4 GiB 恒等映射。
- 新增 first-fit 内核堆，支持分配/释放/合并，并在 E820 上自动选安全区域。
- 新增 16 槽 RAM 文件系统与 `ls/cat/write/touch/rm`。
- Shell 新增 16 条历史、↑/↓、←/→、Home/End、Delete 行编辑。
- 新增 ACPI 表解析：`poweroff` 真正关机（QEMU 进程退出），`reboot` 优先 ACPI 复位。
- 新增 `sysinfo`、`sleep`、`beep`、`echo` 等命令；`test.ps1` 扩展为 21 项断言并验证关机。
- 新增 VMware 开箱即用封装：`vmware/Breeze-OS.vmx` + `scripts/vmware.ps1`（BIOS 固件、CD 启动、串口日志、`-Headless`/`-Stop`）。

## 12. 已知限制

- 仅 BIOS 引导；VMware 虚拟机固件需设为 BIOS，UEFI-only 机器需开启 CSM/兼容模式（未实现 UEFI 引导项）。
- 图形仅支持 VBE 24/32 bpp 线性帧缓冲，无 8/16 bpp 与调色板模式；无 GPU 加速。
- 鼠标仅支持 PS/2 设备；USB 鼠标需 BIOS 的 PS/2 兼容模拟。
- 分页为 4 MiB 大页恒等映射，没有按页的权限隔离、缺页处理或进程地址空间。
- 单 CPU、单任务（无调度器/用户态）；堆为内核专用。
- RAMFS 只在内存中，重启即丢；无磁盘驱动。
- 键盘仅支持 PS/2 控制器 + scancode set 1。

## 13. 许可

教学示例代码，可自由修改与分发。
