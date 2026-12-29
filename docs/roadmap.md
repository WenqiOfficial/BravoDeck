# BravoDeck 迭代计划

以 SK02 为首个验证设备，维护一个按需工作的 Windows 控制面板。播放由播放器和原厂驱动负责。面板核对参数、解释故障和辅助恢复，不常驻采集音频。

## v0.2.2 稳定性目标

从 v0.2.1 出发，优先防止设备误判、唤醒后误重启和错误的成功反馈。不增加常驻轮询或外部依赖。

| 场景 | 验收条件 |
| --- | --- |
| 重连或切换设备 | 端点属性中的 USB 前缀和完整实例 ID 忽略大小写，拒绝截断、相似后缀和其他设备。 |
| 登录或唤醒 | 同一轮唤醒只安排一次检查。持续故障才考虑重启。自动操作前复核设备、ASIO 和可见的播放、录音会话，查询失败时跳过。 |
| 手动恢复 | 说明失败原因。只有同一设备的节点与输出端点均就绪才报告成功。USB 重置始终由用户发起。 |
| 资源与回归 | 增加离线误判测试，运行 Release 构建、ASIO 隔离检查、面板绘制与资源采样。核对安装器、便携包版本和摘要。 |

真实休眠、发声、提权安装与硬件操作单独记录。模拟消息、端点可枚举和数字电平都不能证明耳机实际出声。

本地候选版已完成代码、离线测试和打包。见[实测范围与待验项](hardware.md)及[资源采样](maintenance.md)。下次有条件测试时，优先做真实唤醒和会话占用下的恢复保护验证。

## 后续方向

版本表示优先顺序。以下是基于接口文档、现有代码和[设备记录](hardware.md)的设计判断，未完成的原型不视为真机验证。

| 顺序 | 方向 | 可行性与进入条件 |
| --- | --- | --- |
| 0.3 | 设备诊断与恢复 | 复用 PnP、端点、ASIO，按需查询[默认输出及角色](https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-immdeviceenumerator-getdefaultaudioendpoint)和[音频会话](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nn-audiopolicy-iaudiosessionenumerator)。按故障建议重选输出、重启或[端口重置](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/usbioctl/ni-usbioctl-ioctl_usb_hub_cycle_port)。会话快照可能漏掉新流，零峰值不能证明故障。 |
| 0.3 | 声道试听、记录与反馈 | 用户主动启动[共享模式左右试听](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream)。提示先降低耳放音量，短时淡入、随时停止、不改系统音量。只保留有限恢复事件，复制前预览白名单字段，去掉路径、实例号和进程名。 |
| 0.4 | Mini Deck 与托盘 | 复用面板进程、数码管和翻板，支持双击展开、[置顶](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos)、贴边和跨屏恢复位置。[托盘菜单](https://learn.microsoft.com/en-us/windows/win32/shell/notification-area)按需读格式和预设，悬停信息注明缓存状态，托盘不常驻 Core Audio。原型先比较迷你模式与完整面板开销。 |
| 0.4 | 视觉与动画 | 打磨数码管暗段、旋钮刻度、按压、状态灯、设备切换和二级页面。按实际连接状态反馈，尊重关闭动画设置。按[每显示器 DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows)检查 100%、125%、150%、200% 的绘制和命中。 |
| 0.5 | 场景、快捷键、配置 | 预设支持命名、按项应用和导入预览。[格式探测](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-isformatsupported)不能保证共享格式写入成功，先验证再回读，部分失败逐项说明。ASIO 偏好由宿主共享，忙时不写。[快捷键](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey)默认关闭，冲突时可改。 |
| 0.6 | 多设备 | 先实测两台同名设备、离线重连和不同驱动版本。按能力显示输入、峰值和写入支持。原厂状态区没有实例 ID，多台设备时不把 ASIO 流归给某一台。INF 条目不能代替真机证据。 |
| 1.0 前 | 安装与更新 | 用户主动打开[最新正式版](https://github.com/WenqiOfficial/BravoDeck/releases/latest)，需要比较版本时按需调用[发布接口](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)。[隔离安装验证](https://jrsoftware.org/ishelp/topic_setupcmdline.htm)覆盖两种安装范围、修复、降级、文件占用与卸载。有可信签名与回滚保障后再评估自动执行更新。 |

## 性能口径

对比同一机器、构建类型、DPI 和播放状态。记录包体积、[私有提交与工作集](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex)、空闲 CPU 时间和[绘图对象数](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguiresources)。托盘私有提交以 2 MiB 为目标，面板与托盘合计 8 MiB 为待测目标。托盘空闲时无周期性扫描，重复绘制后对象数稳定。动画以 60 Hz 为目标，定时器间隔不能充当实测帧率。

## 暂缓

SK02 的机身音量和 ASIO 硬件电平缺乏可靠读数，保留 Windows 音量和流详情翻板。[软件峰值表](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nn-endpointvolume-iaudiometerinformation)和[共享混音回环](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording)无法通用覆盖直出链路。频谱、均衡、[系统音效处理](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/audio-processing-object-architecture)和自研驱动会增加处理、部署与兼容性负担，暂不进入主程序。没有端到端测量前不宣称音质或实际延迟改善。
