# BravoDeck

[![Windows](https://github.com/WenqiOfficial/BravoDeck/actions/workflows/windows.yml/badge.svg)](https://github.com/WenqiOfficial/BravoDeck/actions/workflows/windows.yml)

面向 BRAVO-HD USB 声卡的轻量 Windows 控制面板。首款适配设备为 Fosi Audio SK02。用一个窗口选择 Windows 共享格式、调整 ASIO 缓冲、查看声道电平，或在唤醒后恢复设备。

[下载安装版](https://github.com/WenqiOfficial/BravoDeck/releases/latest/download/BravoDeck-Windows-x64-Setup.exe) · [下载便携版](https://github.com/WenqiOfficial/BravoDeck/releases/latest/download/BravoDeck-Windows-x64.zip) · [版本与校验值](https://github.com/WenqiOfficial/BravoDeck/releases/latest)

![SK02 完整面板，Windows 共享输出 192.0 kHz、32 bit，ASIO 待机](docs/BravoDeck.png)

## 开始使用

系统要求为 Windows 10 2004 或更高版本，x64。已有 BRAVO-HD 的用户解压便携版后运行 `BravoDeck.exe` 即可。安装版提供开始菜单入口及卸载功能。从 0.2.1 安装器开始，升级时确认版本与目录并点击「更新」，安装器会自动关闭原程序并覆盖安装。

0.7.1 起，首次安装使用独立的 `BravoDeck` 子目录。卸载默认保留设置，用户可选择只清理本账户的偏好。详情见[安装和卸载说明](docs/QuickStart.md#安装)、[安装位置示例](docs/InstallLocation.png)和[卸载选项](docs/Uninstall.png)。

首次安装原厂驱动时，在齿轮菜单中点击「官方驱动安装」。程序从 Fosi 支持页获取 SK02 驱动包，校验后打开 SaviAudio 安装向导。离线安装可以直接选择本地原始 ZIP 或 MSI。驱动与 ASIO 由原厂安装包提供，使用独立的授权条款。[快速开始](docs/QuickStart.md) · [Fosi 支持页](https://support.fosiaudio.com/products/sk02)

| 操作 | 位置 |
| --- | --- |
| 区分同名声卡 | 点击顶栏设备名，核对短编号、驱动版本及当前设备能力。[多设备模拟示例](docs/Devices.png) |
| 切换输出或录音端点格式 | Windows 共享区域，选择驱动报告的候选组合，以系统回读为准 |
| 调节 Windows 音量、静音、左右联动 | 系统音量旋钮与声道页。SK02 机身音量同步暂不可用 |
| 选择 ASIO 位深和 5 到 100 ms 缓冲 | 在「ASIO 偏好」中设置。多台 BRAVO-HD 设备同时连接时，驱动偏好全局只读 |
| 查看当前 ASIO 播放格式与缓冲 | SK02 直出时看左上数码屏，电平表翻面显示编码、缓冲帧数和时长 |
| 快速切换低延迟、日常、稳定预设 | [设置页示例](docs/Settings.png) |
| 检查 BravoDeck 更新 | 齿轮 → [检查更新](docs/Updates.png)。自动更新默认关闭，开启后自动下载并打开向导，安装需手动确认 |
| 保存、对比和切换常用配置 | 完整面板或设置页底部的「场景」，可按项应用或导出为文件 |
| 排查无声、核对左右声道 | 「诊断与恢复」查看默认输出、静音、会话及共享播放进度，可在「声道试听」播放 3.2 秒立体声短曲或单独对比左右声道 |
| 重启音频接口、重置 USB 和查看结果 | 「诊断与恢复」→「设备恢复」，对照操作前后的共享格式和播放时钟，保留最近五次操作结果 |
| 反馈故障 | 「诊断与恢复」→「诊断报告」，核对内容后手动复制 |
| 登录与唤醒检查 | 设置页，默认关闭。0.2.2 起检测到活动音频会话会跳过自动恢复。实际重启需要管理员权限 |

### 场景

把录音、听音乐和看电影时常用的设置分别存成场景。下图中，点「应用所选」可切换到 48 kHz、24 bit 和 5 ms 缓冲。如果只想缩短缓冲，取消选择「共享输出」和「ASIO 位深」即可。快捷键默认关闭，启用后只打开预览。

![场景示例，左列为当前设置，右列为模拟的录音配置](docs/Scenes.png)

### Mini Deck

双击数码屏或按 **Ctrl+M**，把主面板收成一块可置顶的仪表。拖动顶栏可以贴边，按住 Shift 可暂时关闭吸附。右键点击托盘图标可查看共享输出格式和 ASIO 预设，或直接选择视图。

![Mini Deck 模拟 ASIO 播放，96.0 kHz、32 bit、960 帧](docs/MiniDeck.png)

### 播放停滞排查

播放器卡住时，声卡有可能仍被 Windows 识别。下图按 SK02 实测数值重绘。0.3.1 起通过短时静音流检查共享播放进度。若 SK02 确认停滞，先停止播放和录音、调低耳放，再手动重置 USB 端口。已发布版本见 [GitHub Releases](https://github.com/WenqiOfficial/BravoDeck/releases/latest)。

![音频设备在线、播放会话活动，但 19200 帧始终未消耗](docs/PlaybackStall.png)

设备重新连接后，留在「设备恢复」页查看复查结果。即使两次都显示 192 kHz，播放时钟也可能从停滞变为正常。点「重新检查」只更新右栏，不会重启声卡。请在播放器中确认实际声音。

![操作前后对照示例，模拟 SK02 重置 USB 后播放时钟恢复](docs/RecoveryReview.png)

[查看 Windows 输出已静音的诊断示例](docs/Diagnostics.png)

## 兼容性与性能

从 0.2.0 起，面板可以在 SK02 通过 ASIO 播放时显示实时格式和缓冲信息。已在 SK02 上核对共享格式、ASIO 播放读数，以及重启和 USB 重置后的输出端点。USB 重置请求 Windows 重新枚举设备，物理供电行为取决于硬件。更多信息见[兼容性记录](docs/hardware.md)。

程序使用原生 Win32 和 GDI。关闭窗口后面板进程退出，有安装或恢复任务时等任务完成后退出。托盘按事件唤醒。开发机单次测量中，仅托盘的私有提交约 1.46 MiB，打开 Mini Deck 后合计约 6.75 MiB，完整面板与托盘合计约 7.13 MiB。[工作集与测量条件](docs/maintenance.md#资源占用)

## 编译

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载、Windows SDK、CMake 3.23 或更高版本。用 PowerShell 7 执行以下命令。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
./scripts/package.ps1
```

打包脚本会先编译 `build/Release/BravoDeck.exe`，首次运行时下载并校验固定版本的 Inno Setup 工具包，在 `dist` 生成安装程序、便携 ZIP 和 SHA-256 校验文件。可用 `-BuildDir` 指向本项目的其他 CMake 构建目录，用 `-OutputDir` 单独存放测试包。

[架构与交互](docs/architecture.md) · [迭代计划](docs/roadmap.md) · [维护和发布](docs/maintenance.md) · [参与贡献](CONTRIBUTING.md) · [安全报告](SECURITY.md) · [版本历史](CHANGELOG.md)

BravoDeck 是独立社区项目。自有代码与图标采用 [MIT](LICENSE) 许可。产品名称与商标归各自所有者所有。
