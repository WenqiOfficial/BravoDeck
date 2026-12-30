# 架构与交互

## 生命周期

同一个可执行文件按启动方式承担不同工作。通常启动时创建当前登录会话唯一的托盘进程。它接收 Explorer 重建、系统电源、托盘点击和显示面板消息。面板单独初始化 COM 和 Core Audio。正常收起后面板进程退出。若有安装或恢复任务，隐藏的面板先释放音频绑定与绘制缓存，保留任务句柄，完成后通知托盘并退出。再次打开可继续查看进度。

右键菜单由同一程序的短时进程 `--tray-menu` 显示。工作线程按首选设备实例匹配共享输出，最多等待 600 ms，超时或不可用显示横线。菜单和设置页共用 ASIO 预设表。托盘核对菜单进程 ID，接收编码后的采样率和位深，读取驱动偏好并在提示中注明缓存时间。菜单关闭后退出子进程，托盘不保留音频接口，也不定时更新读数。

| 目录 | 职责 | 主要入口 |
| --- | --- | --- |
| src/app | 托盘、启动项、子进程及安装入口 | main.cpp |
| src/audio | Windows 端点匹配、格式、音量、电平和声道试听 | Endpoint、checkOutput、playTest |
| src/drivers | 原厂 ASIO 状态、偏好与版本 | readAsio、setAsio |
| src/devices | 设备枚举、诊断、恢复和操作记录 | devices、diagnose、recover、recordRecovery |
| src/scenes | 场景编解码、存储、分项检查与执行 | Scene、planScene、commitScene |
| src/ui | 交互状态、窗口定位、输入与 GDI 绘制 | Panel、Placement、Face |
| resources | 清单、版本、图标及嵌入式原厂安装流程 | app.rc.in |
| packaging、scripts | 当前用户或所有用户安装、便携打包及摘要 | BravoDeck.iss、package.ps1 |

## 从设备到界面

Configuration Manager 按 USB 枚举器查找已连接设备，用驱动服务或已知 SK02 接口筛选。Core Audio 属性保存底层设备实例，匹配完整实例后才绑定端点。设备选择按用户保存在 HKCU 下的 Software\BravoDeck。ASIO 偏好沿用厂商已有的用户级设置。两个相同型号的 DAC 可有独立的 Windows 端点，但共享原厂 ASIO 偏好。

BRAVO-HD 运行状态缺少 USB 实例 ID。仅当选中输出、设备使用原厂驱动且已连接的原厂驱动设备只有一台时，数码屏才跟随 ASIO 流。其他情况下单独在底栏显示运行中的 ASIO 流。下方两组设置始终读取 Windows 共享格式与 ASIO 偏好。

WM_DEVICECHANGE 和 IMMNotificationClient 通知合并后触发后台扫描。工作线程独立初始化 COM，只传回端点 ID、候选格式和设备信息。面板线程按 ID 重新绑定音频接口。扫描期间的新请求合并到下一轮，过期结果不用于切换设备。

音量变化由 IAudioEndpointVolumeCallback 通知。可见时每 700 ms 读取 ASIO 状态，回调注册失败时同时读取音量。每 7 秒校对一次共享格式、音量、驱动路径与偏好。电平表在有信号时约 30 Hz 采样，安静时降至 8 Hz，仅在显示段变化时重绘。峰值保持 750 ms。ASIO 直出且缺少硬件峰值表时暂停电平采样。面板复用字体、内存 DC 与翻板位图，在 DPI 或显示环境变化时重建缓存。

## 场景与快捷键

每个场景独立保存在当前用户 `Software\BravoDeck` 下的 `SceneV1_1` 至 `SceneV1_3`。每个值的第一位是快捷键数字，0 表示关闭。其余内容和单场景导出格式相同。导出只包含用户输入的名称及音频参数，不写入快捷键、设备标识、程序路径、音量或恢复设置。

`.bdeck` 使用 UTF-8 和 LF 换行。首行为 `BravoDeck Scene 1`，第二行为名称（最多 24 个 UTF-16 代码单元），第三行依次为共享采样率（Hz）、共享位深、ASIO 位深和缓冲（ms），以单个空格分隔，末尾保留换行。最后两项均为 0 表示未保存 ASIO 偏好。读取最多接受 512 字节，按支持的参数组合验证，再重新编码比对全文。导出时先写同目录临时文件。导入预览不修改当前槽位，确认时保留本地快捷键。

应用前重新查找所选设备的输出端点并核对实例。共享输出要求会话空闲且格式完全匹配。ASIO 仅在驱动空闲时写入，将通过检查的位深和缓冲合并为一次调用。两个接口各自回读并显示结果，互不回滚。驱动报告占用或状态未知时阻止变更。参数只在点击「应用所选」时提交。

托盘通过 `RegisterHotKey` 注册用户启用的组合键，收到 `WM_HOTKEY` 后定位场景预览。改键时先尝试注册新组合，成功后才释放旧组合。删除场景、停用或退出托盘时释放绑定。无需轮询键盘，也不需要在托盘中加载面板。

## Mini Deck

完整面板和 414 × 264 的 Mini Deck 共用一个窗口、音频绑定和数码屏绘制函数。切换时清除旧命中区域，保持电平和翻板状态。进入 Mini Deck 后释放旋钮位图，音量回调只同步隐藏的旋钮值。翻板和电平仍按原来的频率局部重绘。

当前用户的 `Software\BravoDeck\PanelLayoutV1` 保存视图、置顶偏好、显示器名称和窗口在可移动范围内的相对位置。靠近工作区边界 10 个逻辑像素时吸附。切换尺寸或缩放时重新计算可移动范围，工作区不足时按比例缩小。布局损坏时居中打开完整面板，原屏幕断开时在主屏恢复相对位置。

## 交互与视觉

576 × 542 逻辑像素是面板设计基准。DPI 改变时使用同一套逻辑坐标映射绘制和点击。前面板以石墨灰、琥珀色选中态、绿色连接状态区分读数层和操作层。设备选择器固定在顶栏，底部保留反馈和恢复入口。按键、数码字符、指示灯、旋钮和电平段统一在 Face 中绘制。修改布局时同步检查键盘焦点与命中区域。

按键悬停、旋钮跟随和二级页面分别在 96、136、144 ms 内完成，按经过时间计算，复用一个短时定时器。拖动时直接跟随系统回读，外部音量再次变化时从当前指针位置继续。单独转动时只绘制 146 × 146 的旋钮区域，保留按键命中表。主面板的显示区位置固定。系统关闭窗口动画时首帧直接呈现最终状态。

电平表与 ASIO 详情共用一块翻板，按单调时钟推进约 280 ms，切换方向时从当前角度折返。翻转只重绘 359 × 68 逻辑像素，在现有绘制缓冲区内缩放。进程不接管播放数据或改变播放器的音频线程优先级。

## 诊断和试听

打开「诊断与恢复」、切换到试听或手动刷新时，面板在后台扫描中按所选实例读取输出端点、共享格式、默认多媒体和通信角色、静音状态、峰值及会话。设备变更、默认输出变更和音量通知也会触发合并后的复查。托盘没有增加定时查询。显示的时间为快照生成时间，ASIO 状态是驱动全局值。

首次进入诊断、主动复查和进入试听时，在快照之后针对同一输出端点发起一次 WASAPI 共享检测。采用当前混音格式，申请 100 ms 缓冲，只提交一次 [静音标记](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/ne-audioclient-_audclnt_bufferflags)，不写入测试音。允许已有 Windows 播放会话，ASIO 已加载、录音活动或会话状态不明时跳过。普通端点枚举和托盘空闲时不会启动此检测。

每 40 ms 核对一次 [排队帧数](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getcurrentpadding)、[播放时钟](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclock-getposition)和[设备位置](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclock2-getdeviceposition)。确认缓冲消耗和位置前进后提前结束。判定停滞需要约一秒内至少八次有效观测，缓冲始终全满，流位置为零，设备位置可读取且不变。读数矛盾、时钟读取失败或采样超时均不能判定停滞。进度正常也不能证明耳机实际出声。

诊断报告由固定字段生成。设备型号只允许已识别的 SK02、通用 USB Audio 或未选择。版本只接受长度受限的数字和点。预览和剪贴板从同一份字段列表取值。输出端点 ID 仅供程序内部精确寻址。

试听线程重新核对实例、端点 ID、Windows 会话、音量状态与 ASIO，按 ID 打开 [WASAPI 共享输出](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream)。只接受双声道 32 位浮点混音格式，指定了声道掩码时须为前左和前右。普通播放会话可以混音。录音活动、会话未知、ASIO 占用、静音、已检测到的停滞或独占输出都会阻止试听。此规则不改变自动恢复对空闲状态的要求。

原创短曲《琥珀》的 [MIDI 音符表](../src/audio/chime.h) 包含起点、时值、音高、力度和声道。以 100 ms 为一步，左、右各八步，合奏十六步。单侧试听复用开头八步，另一侧写零。按可用帧数合成带起音和衰减的电钢琴音色，不调用系统 MIDI 输出，不缓存整段音频。峰值上限按 1/64 测试，实际响度取决于耳放和耳机。

试听页用内置音色离线计算左右声道的波形预览，每侧只保留 112 个峰值。播放位置按已写入帧数减去队列剩余帧数计算，用于更新波形游标和声道指示。播放循环的时限为曲长加 1.8 秒。停止、Esc、切页、关闭和休眠会请求中止，目标失效时不改用默认输出。会话检查是快照，无法排除稍后加入的其他音频流。

## 恢复状态

开启自动恢复后，登录或收到 [PBT_APMRESUMEAUTOMATIC](https://learn.microsoft.com/en-us/windows/win32/power/pbt-apmresumeautomatic) 时，托盘延时 8 秒检查首选设备。用户返回时可能收到的第二种通知不重复安排检查。持续故障在 4 秒后复核一次。提权进程取得恢复锁后再次读取首选设备和当前状态。每轮最多重启一次。

对已启动且端点在线的 SK02，开启上述选项后会检测共享播放进度。首次停滞后间隔四秒复查，仍为原设备、原输出且再次停滞才发出托盘提醒。这条路径不触发提权、自动重启或 USB 重置。

只有设备未启动、报告故障或缺少输出端点时才考虑自动重启。设备离线、被禁用、状态未知或 ASIO 已加载时跳过。通过 [IAudioSessionEnumerator](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nn-audiopolicy-iaudiosessionenumerator) 获取会话快照，检测到运行中的会话或查询失败均跳过自动重启。若其他活动端点身份不可读，也保守跳过。快照不能排除刚创建的流，不采集音频，也不按峰值判断设备是否故障。

设备属性只去掉已知的 `{1}.` 前缀，完整实例 ID 忽略大小写匹配。手动 USB 重置先找到复合设备父节点与所在集线器，逐端口匹配驱动键。找不到准确目标时返回错误。重启命令结束或端口重置返回后，恢复进程持锁等待约 10 秒，按原 ID 重新定位设备节点。节点已启动、没有报告故障且 Windows 输出端点可用时才报告就绪。

手动恢复和清空历史需要二次确认，确认按钮与原操作按钮错开以防双击。面板或唤醒检查进程以当前用户身份将最近五条结果写入 `HKCU\Software\BravoDeck` 下的 `RecoveryHistoryV1`。每项只含 UTC 时间、操作类型和结果码，所有设备共用。自动复核后跳过的重启不生成成功记录。清空和追加共用短时互斥锁，损坏的记录可在界面中手动清空。

[Windows 设备格式](https://learn.microsoft.com/windows/win32/coreaudio/device-formats) · [端口重置](https://learn.microsoft.com/windows-hardware/drivers/ddi/usbioctl/ni-usbioctl-ioctl_usb_hub_cycle_port) · [USB 重新枚举](https://learn.microsoft.com/windows-hardware/drivers/usbcon/how-to-recover-from-usb-pipe-errors)
