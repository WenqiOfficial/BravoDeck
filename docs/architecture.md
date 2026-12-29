# 架构与交互

## 生命周期

同一个可执行文件按启动方式承担不同工作。通常启动时创建当前登录会话唯一的托盘进程。它接收 Explorer 重建、系统电源、托盘点击和显示面板消息。面板单独初始化 COM 和 Core Audio。正常收起后面板进程退出。若有安装或恢复任务，隐藏的面板先释放音频绑定与绘制缓存，保留任务句柄，完成后通知托盘并退出。再次打开可继续查看进度。

| 目录 | 职责 | 主要入口 |
| --- | --- | --- |
| src/app | 托盘、启动项、子进程及安装入口 | main.cpp |
| src/audio | Windows 端点匹配、格式、音量、电平和声道试听 | Endpoint、checkOutput、playTest |
| src/drivers | 原厂 ASIO 状态、偏好与版本 | readAsio、setAsio |
| src/devices | 设备枚举、诊断、恢复和操作记录 | devices、diagnose、recover、recordRecovery |
| src/ui | 交互状态、输入与 GDI 绘制 | Panel、Face |
| resources | 清单、版本、图标及嵌入式原厂安装流程 | app.rc.in |
| packaging、scripts | 当前用户或所有用户安装、便携打包及摘要 | BravoDeck.iss、package.ps1 |

## 从设备到界面

Configuration Manager 按 USB 枚举器查找已连接设备，用驱动服务或已知 SK02 接口筛选。Core Audio 属性保存底层设备实例，匹配完整实例后才绑定端点。设备选择按用户保存在 HKCU 下的 Software\BravoDeck。ASIO 偏好沿用厂商已有的用户级设置。两个相同型号的 DAC 可有独立的 Windows 端点，但共享原厂 ASIO 偏好。

BRAVO-HD 运行状态缺少 USB 实例 ID。仅当选中输出、设备使用原厂驱动且已连接的原厂驱动设备只有一台时，数码屏才跟随 ASIO 流。其他情况下单独在底栏显示运行中的 ASIO 流。下方两组设置始终读取 Windows 共享格式与 ASIO 偏好。

WM_DEVICECHANGE 和 IMMNotificationClient 通知合并后触发后台扫描。工作线程独立初始化 COM，只传回端点 ID、候选格式和设备信息。面板线程按 ID 重新绑定音频接口。扫描期间的新请求合并到下一轮，过期结果不用于切换设备。

音量变化由 IAudioEndpointVolumeCallback 通知。可见时每 700 ms 读取 ASIO 状态，回调注册失败时同时读取音量。每 7 秒校对一次共享格式、音量、驱动路径与偏好。电平表在有信号时约 30 Hz 采样，安静时降至 8 Hz，仅在显示段变化时重绘。峰值保持 750 ms。ASIO 直出且缺少硬件峰值表时暂停电平采样。面板复用字体、内存 DC 与翻板位图，在 DPI 或显示环境变化时重建缓存。

## 交互与视觉

576 × 542 逻辑像素是面板设计基准。DPI 改变时使用同一套逻辑坐标映射绘制和点击。前面板以石墨灰、琥珀色选中态、绿色连接状态区分读数层和操作层。设备选择器固定在顶栏，底部保留反馈和恢复入口。按键、数码字符、指示灯、旋钮和电平段统一在 Face 中绘制。修改布局时同步检查键盘焦点与命中区域。

悬停、旋钮、翻板和页面过渡使用短时定时器，动画结束后停止。系统关闭窗口动画时直接显示最终状态。电平表与 ASIO 详情共用一块翻板，按单调时钟推进约 280 ms，切换方向时从当前角度折返。翻转只重绘 359 × 68 逻辑像素，在现有绘制缓冲区内缩放。进程不接管播放数据或改变播放器的音频线程优先级。

## 诊断和试听

打开「诊断与恢复」、切换到试听或手动刷新时，面板在后台扫描中按所选实例读取输出端点、共享格式、默认多媒体和通信角色、静音状态、峰值及会话。设备变更、默认输出变更和音量通知也会触发合并后的复查。托盘没有增加定时查询。显示的时间为快照生成时间，ASIO 状态是驱动全局值。

诊断报告由固定字段生成。设备型号只允许已识别的 SK02、通用 USB Audio 或未选择。版本只接受长度受限的数字和点。预览和剪贴板从同一份字段列表取值。输出端点 ID 仅供程序内部精确寻址。

试听线程重新核对实例、端点 ID、Windows 会话、音量状态与 ASIO，按 ID 打开 [WASAPI 共享输出](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream)。只接受双声道 32 位浮点混音格式，指定了声道掩码时须为前左和前右。每次生成单侧 500 Hz、0.7 秒的正弦信号，峰值约 −36 dBFS，首尾各 30 ms 线性渐变。实际听感音量取决于耳放和耳机。

线程只在试听期间工作，按可用帧数填充缓冲，另一声道置零。播放循环最多等待 2.5 秒。停止、Esc、切页、关闭和休眠会请求中止。目标失效时不改用默认输出。会话检查反映启动前的瞬时状态，无法排除稍后加入的其他播放流。

## 恢复状态

开启自动恢复后，登录或收到 [PBT_APMRESUMEAUTOMATIC](https://learn.microsoft.com/en-us/windows/win32/power/pbt-apmresumeautomatic) 时，托盘延时 8 秒检查首选设备。用户返回时可能收到的第二种通知不重复安排检查。持续故障在 4 秒后复核一次。提权进程取得恢复锁后再次读取首选设备和当前状态。每轮最多重启一次。

设备离线、被禁用、状态未知或 ASIO 已加载时跳过。只有发现设备未启动、报告故障或缺少输出端点时，才检查匹配该实例的活动播放和录音端点。通过 [IAudioSessionEnumerator](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nn-audiopolicy-iaudiosessionenumerator) 获取会话快照，检测到运行中的会话或查询失败均跳过自动操作。若其他活动端点身份不可读，也保守跳过。快照不能排除刚创建的流，不采集音频，也不按峰值判断设备是否故障。

设备属性只去掉已知的 `{1}.` 前缀，完整实例 ID 忽略大小写匹配。手动 USB 重置先找到复合设备父节点与所在集线器，逐端口匹配驱动键。找不到准确目标时返回错误。重启命令结束或端口重置返回后，恢复进程持锁等待约 10 秒，按原 ID 重新定位设备节点。节点已启动、没有报告故障且 Windows 输出端点可用时才报告就绪。

手动恢复和清空历史需要二次确认，确认按钮与原操作按钮错开以防双击。面板或唤醒检查进程以当前用户身份将最近五条结果写入 `HKCU\Software\BravoDeck` 下的 `RecoveryHistoryV1`。每项只含 UTC 时间、操作类型和结果码，所有设备共用。自动复核后跳过的重启不生成成功记录。清空和追加共用短时互斥锁，损坏的记录可在界面中手动清空。

[Windows 设备格式](https://learn.microsoft.com/windows/win32/coreaudio/device-formats) · [端口重置](https://learn.microsoft.com/windows-hardware/drivers/ddi/usbioctl/ni-usbioctl-ioctl_usb_hub_cycle_port) · [USB 重新枚举](https://learn.microsoft.com/windows-hardware/drivers/usbcon/how-to-recover-from-usb-pipe-errors)
