# 兼容性记录

## Fosi Audio SK02

| 项目 | 核对结果 |
| --- | --- |
| 音频接口 | USB\VID_262A&PID_0001&MI_01 |
| 参考包 | SaviAudio BRAVO-HD 3.11.0，控制面板 3.11.0.22 |
| Windows 设备服务 | BvoHdUAC，INF 版本 6.0.6001.0 |
| ASIO | 3.10.0.21，32 位和 64 位 |
| 本机实读 | Windows 192 kHz、32 bit、立体声，ASIO 待机、32 bit、10 ms |
| ASIO PCM 播放 | Windows 共享设置为 192 kHz 时，驱动报告 96 kHz、32 bit、960 帧，缓冲为 10.0 ms |
| 硬件电平 | SK02 输出端点报告的硬件支持掩码为 `0x03`，缺少峰值表标志 `0x04`。ASIO 播放时连续采样一秒，左右峰值均为零 |
| 本机可选采样率 | 44.1、48、88.2、96、176.4、192、352.8、384 kHz |
| 参考面板 ASIO 缓冲 | 5、7、10、15、20、30、50、100 ms |
| Windows 音量 | 可用，驱动报告范围为 −63 至 0 dB，步进 1 dB |
| 机身音量同步 | 暂不可用，机身音量由 SK02 实体旋钮调节 |

使用 BRAVO-HD 3.11.0 时，转动 SK02 旋钮后耳机响度发生变化，Windows 主音量和左右声道读数均保持在 100%。USB HID 接口记录了两次单击的按下和释放，旋转期间没有收到音量报告。面板显示所选设备的 Windows 音量。

其他使用 BvoHdUAC 或 BvoFSUac 的设备会进入枚举范围。驱动 INF 的 176 条硬件匹配记录只说明厂商安装包声明了这些接口。其他设备的格式、输入和恢复能力需要逐台核对。使用 Windows usbaudio2 服务时，识别范围限定为上述 SK02 音频接口。

## 接口约定

- 共享模式读取 PKEY_AudioEngine_DeviceFormat。用 IAudioClient 的独占格式探测获取驱动 PCM 候选组合，再尝试通过 IPolicyConfig 设置共享格式并回读。候选组合不能保证 Windows 允许写入。IPolicyConfig 属于 Windows 内部接口，系统版本差异可能导致写入失败，可在「系统声音」切换。
- BRAVO-HD 3.10 的状态区有固定版本标记和布局。面板只在已知版本下同步可写偏好。驱动未加载时从 HKCU\Software\ASIO\BRAVO-HD 获取偏好。BufferSize 以 0.1 ms 为单位，运行缓冲按实际帧数除以采样率计算。
- 参考包原厂面板隐藏 3 ms 档。播放过程中保留实时状态显示，准备或运行状态下禁用偏好编辑。DSD 模式由宿主与硬件协商。
- 单独修改位深或缓冲时只写入对应字段。预设会同时修改两项。写后核对注册表与驱动状态，失败时只尝试恢复仍为本次写入值的字段。原厂接口不提供跨进程事务，出现冲突提示时请核对两项偏好。
- ASIO 直出绕过 Windows 软件峰值表。面板通过 `IAudioMeterInformation::QueryHardwareSupport` 判断端点是否支持硬件电平。SK02 直出期间显示实际缓冲信息，其他具备硬件峰值表的型号仍需真机验证。[Windows 峰值表接口](https://learn.microsoft.com/windows/win32/api/endpointvolume/nn-endpointvolume-iaudiometerinformation)
- 自动检测依据即插即用状态和活动端点。端点正常但模拟输出无声时，请使用手动恢复。USB 端口重置会同时重新枚举同一复合设备的其他接口。

## 0.2.0 验证范围

Windows 的 PnP 查询与设备枚举曾返回仅大小写不同的同一 SK02 实例 ID。面板按完整 ID 忽略大小写匹配。已用自动化测试覆盖首选设备离线和多台同名设备的选择逻辑，双机实测仍待完成。

在一台 SK02 上，确认 Windows 播放会话不活跃、峰值为零且 ASIO 待机后，分别执行了设备重启和 USB 端口重置。两次均返回成功，同一设备输出重新就绪，Windows 格式保持 352.8 kHz / 32 bit，ASIO 偏好保持 32 bit / 10 ms。未验证 USB 物理断电，也未通过听音确认恢复效果。

已完成面板离屏渲染、通知与重绑检查、隔离的 ASIO 写入冲突模拟，以及当前用户安装文件的隔离安装和卸载。仍需实测格式切换后的播放、ASIO 设置在宿主重开后的实际生效、DSD 指示、正式安装环境的升级与卸载、休眠唤醒。未测得端到端延迟或音质变化。

## 驱动来源

程序在用户选择安装后读取 [Fosi SK02 产品支持页](https://support.fosiaudio.com/products/sk02) 的下载地址。当前固定 SHA-256 如下。

| 文件 | SHA-256 |
| --- | --- |
| SK02 driver.zip | `65372e8cb593c608186dcf1b7c717fbe46b2fe454f2ea5c3991db4f0079ad660` |
| BravoHDSwPkgSetup.msi | `ec8d72167f9a2cee52a001b462a980020de120422abdf6b55d76fcacd163f1ad` |

原厂包更新会导致校验停止。更新摘要前需核对官方来源、版本、驱动签名、压缩包条目及 ASIO 布局。
