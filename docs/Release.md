## 声卡重新连接后，播放时钟恢复了吗？

在「诊断与恢复」→「设备恢复」中重启音频接口或重置 USB 后，可直接对照同一声卡的检查时间、输出连接、Windows 共享格式和播放时钟。

- **播放时钟已恢复**　操作前确认停滞，操作后时钟重新前进。请回到播放器确认实际声音。
- **播放时钟仍停滞**　重启音频接口后可从「恢复选项」手动重置 USB。重置后仍停滞时请检查接线和 USB 接口。
- **已连接，时钟待确认**　修正 SK02 连接后未测到播放进度也记为成功的问题。停止录音或关闭占用设备的应用，再点「重新检查」即可。

重新检查只更新右栏，保留操作前读数和原恢复记录。USB 重置仍需手动确认和管理员权限。程序不会自动重置端口。

## 升级

在齿轮菜单选择「检查更新」，点击「立即更新」打开安装向导。也可直接运行 **BravoDeck-Windows-x64-Setup.exe**，确认原安装目录后点击「更新」。便携版用户请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[对照示例](https://github.com/WenqiOfficial/BravoDeck/blob/v0.7.0/docs/RecoveryReview.png) · [操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.7.0/docs/QuickStart.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.6.1...v0.7.0)
