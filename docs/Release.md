## ASIO 实时显示与设备恢复改进

SK02 通过 ASIO 播放时，左上数码屏显示驱动报告的采样率和位深。由于 SK02 没有可读取的硬件峰值表，电平表会翻面显示编码、缓冲帧数和时长。播放器释放音频流后，面板恢复显示 Windows 共享格式和电平。

### 从 0.1.0 升级

- 首选设备离线时不再自动切换到另一台声卡。首次连接多台设备时，请从顶栏选择目标。
- 单独修改 ASIO 位深或缓冲时保留另一项。宿主同时修改配置时，面板会提示核对偏好。
- 修复键盘焦点、左右声道联动与共享格式匹配问题。安装或恢复时收起窗口仍可跟踪任务。
- 在后台扫描设备，按音量变化通知更新面板，复用绘图资源。

### 下载与安装

支持 Windows 10 2004 及以上 x64 系统。安装版选 **BravoDeck-Windows-x64-Setup.exe**，升级时选择原来的安装范围。便携版选 **BravoDeck-Windows-x64.zip**，解压后运行 BravoDeck.exe。可用 **SHA256SUMS.txt** 核对文件。程序与安装器尚未签名。

已安装 BRAVO-HD 的用户可以直接使用。首次安装原厂驱动时，请在设置中选择「官方驱动安装」或「本地 ZIP / MSI」。

已在一台 SK02 上确认重启声卡和重置 USB 后输出端点重新就绪。USB 端口是否实际断电取决于硬件。真实休眠唤醒、DSD 播放和多台声卡切换仍待验证。

[操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.2.0/docs/QuickStart.md) · [兼容性记录](https://github.com/WenqiOfficial/BravoDeck/blob/v0.2.0/docs/hardware.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.1.0...v0.2.0)
