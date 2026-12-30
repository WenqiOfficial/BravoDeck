## 排查播放器卡住、声卡仍显示在线的问题

打开「诊断与恢复」，查看「共享播放进度」。程序会提交一段静音数据，检查 Windows 能否消耗缓冲、播放时钟和设备位置是否前进。没有峰值或读数不完整都不会单独触发停滞提示。

- SK02 显示「播放停滞」时，请先暂停播放、停止录音并调低耳放，再到「设备恢复」手动重置 USB 端口。
- 原「重启声卡」更名为「重启音频接口」。如返回 3010，Windows 需要重启才能完成操作。
- 开启登录或唤醒检查后，同一 SK02 输出连续两次出现播放停滞时只做提醒，不自动重置 USB。
- 「声道试听」新增 3.2 秒原创短曲《琥珀》，先左、再右、最后合奏。也可单独对比同一段 0.8 秒乐句。支持与 Windows 共享播放混音，试听前请调低耳放音量。

运行 **BravoDeck-Windows-x64-Setup.exe**，核对原安装位置后点击「更新」。便携版用户请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.3.1/docs/QuickStart.md) · [兼容性记录](https://github.com/WenqiOfficial/BravoDeck/blob/v0.3.1/docs/hardware.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.3.0...v0.3.1)
