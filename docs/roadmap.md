# BravoDeck 迭代计划

以 SK02 为首个验证设备，维护一个按需工作的 Windows 控制面板。播放由播放器和原厂驱动负责。面板核对参数、解释故障和辅助恢复，不常驻采集音频。

## v0.6.0 多设备支持 · 开发中

从 v0.5.1 建立 `release/v0.6.0`。优先验证两台同名设备同时连接、离线重连和不同驱动版本。沿用现有面板组件，保持托盘按需工作的方式。

| 目标 | 验收条件 |
| --- | --- |
| 设备选择 | 区分同名设备。拔出选中设备后，写入和恢复操作不转向另一台。重新连接时核对实例和端点。 |
| 功能可用性 | 按每台设备实测能力显示输入、峰值和可写参数。无法确认 ASIO 流归属时只显示全局状态。 |
| 兼容性与资源 | 区分模拟测试和真机记录。检查四档缩放、重复切换及空闲占用，沿用托盘 2 MiB、托盘加面板 8 MiB 的私有提交目标。 |

## v0.5.1 页面过渡与自动更新

基于 v0.5.0 的增量更新。[v0.5.1 发行说明与下载](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.5.1)

| 目标 | 验收条件 |
| --- | --- |
| 过渡 | 返回、Esc、重复点击入口、选择设备、诊断标签和分步确认均有明确的切换反馈。快速打断时不闪回，主面板读数、命中区域和最终帧保持一致。遵循 Windows 动画开关，静止后停止绘制。 |
| 检查更新 | 支持手动检查，可选自动更新默认关闭。开启后每天检查，发现新版自动下载到临时目录，核对来源、大小、摘要和版本后打开向导。安装由用户确认。退出或重启后清理临时包，保留无关文件。 |
| 资源与验证 | 复核四档缩放、离线与异常版本、重复切换和后台资源。托盘与含面板私有提交目标为 2 MiB 与 8 MiB。不改变真实音频、安装状态或正式发行文件。 |

六组离线测试通过。已验证四档缩放下的返回画面、反复切换、真实下载、临时包清理和无关文件保留。安装器启动与退出使用模拟进程，未实际升级。详见[验证范围](hardware.md)和[资源采样](maintenance.md#资源占用)。

## v0.5.0 场景、快捷键与配置

从 v0.4.1 创建 `release/v0.5.0`。保留原有三个 ASIO 快速预设，新增三个可命名场景位，支持在同一块面板上对照、选择和应用。优先保证播放安全，不把系统音量、默认设备、机身状态或恢复操作写入场景。

| 目标 | 验收条件 |
| --- | --- |
| 保存与应用 | 从当前共享输出和驱动偏好建立场景。按共享格式、ASIO 位深和缓冲分项选择，应用前核对目标和占用，应用后逐项显示回读结果。未知格式不替换成近似值。 |
| 迁移配置 | 单个场景可导出。导入先预览，确认后才写入本地场景，不自动改声音。拒绝无效版本、格式、越界和额外字段。 |
| 全局快捷键 | 默认关闭，按场景绑定。冲突可改，快捷键只定位到对应预览。使用系统消息，托盘不新增轮询。 |
| 交付 | 沿用现有数码屏与按键，验证四档 DPI、离线策略、隔离交互和资源采样。托盘与含面板私有提交目标仍为 2 MiB 与 8 MiB。保留正式版文件。 |

五组离线测试通过。已核对四档缩放和隔离副本的场景保存、迁移、取消与冲突处理。仅托盘私有提交约 1.45 MiB，打开场景页后合计约 7.34 MiB。真实按键注册、原生文件对话框、音频写入及升级等仍待实测。已于 2026-12-30 [发布 v0.5.0](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.5.0)。详见[验证范围](hardware.md)和[资源采样](maintenance.md#资源占用)。

## v0.4.1 视觉与动画

从 v0.4.0 建立 `release/v0.4.1`。保留石墨色面板、固定数码位、琥珀色背光和 ASIO 翻板。沿用 Win32 与 GDI，不增加常驻线程和音频查询。

| 目标 | 验收条件 |
| --- | --- |
| 读数与控件 | 两种视图共用暗段与状态灯。旋钮的主次刻度可区分，按下、悬停和键盘焦点各有反馈，禁用项不响应。 |
| 设备与二级页面 | 当前选择与连接状态分开呈现。切换中不显示旧设备的读数，失败时不报成功。二级页面使用一致的边距、标签和数值对齐。 |
| 动画与开销 | 拖动直接跟手，外部音量变化按经过时间过渡。关闭动画时首帧完整，动画结束后停止重绘。以 100%、125%、150%、200% 复验命中与局部绘制，核对托盘 2 MiB、含面板 8 MiB 的私有提交目标。 |

四组离线测试通过。已复现并修复关闭动画时的高亮延迟，四档缩放下旋钮区域与全图逐像素比对一致。仅托盘私有提交约 1.44 MiB，完整面板与托盘合计约 7.16 MiB。详见[资源采样](maintenance.md#资源占用)和[验证范围](hardware.md)。已于 2026-12-30 [发布 v0.4.1](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.4.1)。

## v0.4.0 Mini Deck 与托盘

从 v0.3.1 建立 `release/v0.4.0`。Mini Deck 复用完整面板的显示区，便于工作时查看当前格式和电平。视觉与文案遵循[面板规范](maintenance.md)。以 v0.3.1 为资源对照，托盘私有提交目标 2 MiB，面板与托盘合计目标 8 MiB。

| 顺序 | 验收条件 |
| --- | --- |
| 1. 迷你视图 | 同一面板进程复用现有数码管、状态灯和 ASIO 翻板。双击展开后保留设备选择、输入输出和播放状态。切换视图不写入音频设置。 |
| 2. 资源对照 | 在相同 DPI 和播放状态下记录仅托盘、迷你视图和完整面板的私有提交、工作集、空闲 CPU 和 GDI 对象数。重复切换后对象数稳定，托盘不增加周期性查询。 |
| 3. 窗口与托盘 | 核对置顶、贴边和跨屏位置恢复。以 100%、125%、150%、200% 检查绘制与点击，关闭动画时立即切换。托盘菜单按需读取格式和预设，区分缓存与当前读数。 |

2026-12-30 [v0.4.0](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.4.0) 增加 Mini Deck 和托盘按需查询。四组离线测试通过，已验证四档缩放下的绘制、点击与翻板重绘。隔离桌面上连续切换 100 次，迷你视图 GDI 对象数保持 58。仅托盘、Mini Deck 和完整面板均满足本轮[私有提交目标](maintenance.md#资源占用)。[验证范围](hardware.md)区分了 SK02 只读核对、模拟状态和待实测项目。

## v0.3.1 播放停滞检测

复现 SK02 在系统识别正常、播放器却无法前进时的故障。要求从实际播放进度中识别卡住的共享输出，避免把零峰值、正常静音、设备占用或单次采样失败当成停滞。手动恢复时区分音频接口和整个 USB 设备。登录或唤醒检查只对重复确认的播放停滞发出提醒。[现场核对记录](hardware.md)

2026-12-30 [v0.3.1](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.3.1) 增加播放时钟检测和左右声道试听波形。已在一台 SK02 上核对 USB 重置前后的播放进度。试听音频和中止流程通过离线测试，实际听音与完整休眠唤醒流程仍待验证。

## v0.3.0 设备诊断与恢复

用户遇到无声时，先确认输出去了哪里、是否有程序正在使用设备，再决定是否试听或恢复。沿用现有窗口尺寸、配色和原生控件，不改变音频路由或增加托盘轮询。

| 目标 | 验收条件 |
| --- | --- |
| 按需诊断 | 进入诊断页或刷新时异步获取所选设备的节点、输出端点、默认播放角色、播放和录音会话、音量及 ASIO 状态。区分不可用、未知和未发现活动，提供下一步建议。 |
| 左右试听 | 明确提示先调低耳放，只向所选立体声输出播放一次带淡入淡出的短测试音。支持立即停止、离页取消，忙碌或设备变化时不转到默认设备。不修改音量和格式。 |
| 恢复记录 | 保留手动重启、USB 重置和实际自动重启的最近五条结果，允许清空。记录不含设备实例、进程名或音频内容，保留 v0.2.2 的自动保护。 |
| 诊断报告 | 使用白名单生成固定字段，复制前预览相同内容。无设备序列号、用户名、文件路径和程序列表，不联网发送。 |
| 交付 | 回归设备选择和恢复保护，验证诊断分支、报告、历史上限、左右采样和中止。只读核对 SK02，在隔离环境检查交互与绘制，生成本地安装版和便携版。 |

已于 2026-12-29 [发布](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.3.0)。[硬件与离线核对](hardware.md)记录了真机只读结果和待验项。[占用对照](maintenance.md)包含主面板和诊断页的独立采样。后续优先核对实际听音、停止与设备重连，真实恢复和安装范围需单独验证。

## v0.2.2 稳定性目标

从 v0.2.1 出发，优先防止设备误判、唤醒后误重启和错误的成功反馈。不增加常驻轮询或外部依赖。

| 场景 | 验收条件 |
| --- | --- |
| 重连或切换设备 | 端点属性中的 USB 前缀和完整实例 ID 忽略大小写，拒绝截断、相似后缀和其他设备。 |
| 登录或唤醒 | 同一轮唤醒只安排一次检查。持续故障才考虑重启。自动操作前复核设备、ASIO 和可见的播放、录音会话，查询失败时跳过。 |
| 手动恢复 | 说明失败原因。只有同一设备的节点与输出端点均就绪才报告成功。USB 重置始终由用户发起。 |
| 资源与回归 | 增加离线误判测试，运行 Release 构建、ASIO 隔离检查、面板绘制与资源采样。核对安装器、便携包版本和摘要。 |

真实休眠、发声、提权安装与硬件操作单独记录。模拟消息、端点可枚举和数字电平都不能证明耳机实际出声。

已于 2026-12-29 [发布](https://github.com/WenqiOfficial/BravoDeck/releases/tag/v0.2.2)。见[实测范围与待验项](hardware.md)及[资源采样](maintenance.md)。下次有条件测试时，优先做真实唤醒和会话占用下的恢复保护验证。

## 迭代方向与依据

版本表示优先顺序。以下是基于接口文档、现有代码和[设备记录](hardware.md)的设计判断，未完成的原型不视为真机验证。

| 顺序 | 方向 | 可行性与进入条件 |
| --- | --- | --- |
| 0.3 | 设备诊断与恢复 | 复用 PnP、端点、ASIO，按需查询[默认输出及角色](https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-immdeviceenumerator-getdefaultaudioendpoint)和[音频会话](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nn-audiopolicy-iaudiosessionenumerator)。按故障建议重选输出、重启或[端口重置](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/usbioctl/ni-usbioctl-ioctl_usb_hub_cycle_port)。会话快照可能漏掉新流，零峰值不能证明故障。 |
| 0.3 | 声道试听、记录与反馈 | 用户主动启动[共享模式左右试听](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream)。提示先降低耳放音量，短时淡入、随时停止、不改系统音量。只保留有限恢复事件，复制前预览白名单字段，去掉路径、实例号和进程名。 |
| 0.4 | Mini Deck 与托盘 | 复用面板进程、数码管和翻板，支持双击展开、[置顶](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos)、贴边和跨屏恢复位置。[托盘菜单](https://learn.microsoft.com/en-us/windows/win32/shell/notification-area)按需读格式和预设，悬停信息注明缓存状态，托盘不常驻 Core Audio。原型先比较迷你模式与完整面板开销。 |
| 0.4 | 视觉与动画 | 打磨数码管暗段、旋钮刻度、按压、状态灯、设备切换和二级页面。按实际连接状态反馈，尊重关闭动画设置。按[每显示器 DPI](https://learn.microsoft.com/en-us/windows/win32/hidpi/high-dpi-desktop-application-development-on-windows)检查 100%、125%、150%、200% 的绘制和命中。 |
| 0.5 | 场景、快捷键、配置 | 预设支持命名、按项应用和导入预览。[格式探测](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-isformatsupported)不能保证共享格式写入成功，先验证再回读，部分失败逐项说明。ASIO 偏好由宿主共享，忙时不写。[快捷键](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey)默认关闭，冲突时可改。 |
| 0.5.1 | 页面过渡与软件更新 | 补齐返回动画，沿用现有设置控件。按需检查正式版，自动下载由用户开启，安装由用户确认。 |
| 0.6 | 多设备 | 先实测两台同名设备、离线重连和不同驱动版本。按能力显示输入、峰值和写入支持。原厂状态区没有实例 ID，多台设备时不把 ASIO 流归给某一台。INF 条目不能代替真机证据。 |
| 1.0 前 | 安装与更新 | 使用[最新正式版](https://github.com/WenqiOfficial/BravoDeck/releases/latest)及[发布接口](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)核对版本与文件。[隔离安装验证](https://jrsoftware.org/ishelp/topic_setupcmdline.htm)覆盖两种安装范围、修复、降级、文件占用与卸载。发布者签名、失败回滚与无人值守安装仍待评估。 |

## 性能口径

对比同一机器、构建类型、DPI 和播放状态。记录包体积、[私有提交与工作集](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex)、空闲 CPU 时间和[绘图对象数](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getguiresources)。托盘私有提交以 2 MiB 为目标，面板与托盘合计 8 MiB 为待测目标。托盘空闲时无周期性扫描，重复绘制后对象数稳定。动画以 60 Hz 为目标，定时器间隔不能充当实测帧率。

## 暂缓

SK02 的机身音量和 ASIO 硬件电平缺乏可靠读数，保留 Windows 音量和流详情翻板。[软件峰值表](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nn-endpointvolume-iaudiometerinformation)和[共享混音回环](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording)无法通用覆盖直出链路。频谱、均衡、[系统音效处理](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/audio-processing-object-architecture)和自研驱动会增加处理、部署与兼容性负担，暂不进入主程序。没有端到端测量前不宣称音质或实际延迟改善。
