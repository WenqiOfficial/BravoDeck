## 唤醒后更谨慎地恢复声卡

开启「登录或唤醒后自动恢复」后，BravoDeck 会先确认设备持续异常。如果检测到 Windows 正在播放或录音、ASIO 已加载，或者无法确认会话状态，本次自动恢复会跳过。自动恢复仍默认关闭，不会自动重置 USB。

- 修正 USB 前缀大小写不同时可能漏认输出端点的问题。同一轮唤醒不再因用户稍后返回而重复安排检查。
- 恢复页区分设备未启动、Windows 设备错误和输出端点不可用。恢复后会核对同一设备的启动状态与输出端点。
- 「已就绪」表示 Windows 端点可用。若耳机仍无声，请检查播放器输出选择和声卡输入。手动重启或重置 USB 前请先停止播放和录音。

运行 **BravoDeck-Windows-x64-Setup.exe**，核对原安装位置后点击「更新」。便携版用户请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.2.2/docs/QuickStart.md) · [兼容性记录](https://github.com/WenqiOfficial/BravoDeck/blob/v0.2.2/docs/hardware.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.2.1...v0.2.2)
