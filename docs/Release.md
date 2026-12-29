## 从无声排查到左右声道试听

从主面板右下角打开「诊断与恢复」。先看默认输出、静音状态和音频会话，再决定是否需要试听或重启声卡。状态附有快照时间，按「重新检查」可刷新。

- **先调低耳放音量**，停止播放和录音并释放 ASIO。可向所选立体声输出单独发送 0.7 秒的左声道或右声道测试音。按 Esc、停止或离开试听页可中止。设备忙或无法确认空闲时不会播放。
- 手动重启和重置 USB 都需要再次确认。可查看或清空当前 Windows 账户最近五条恢复结果。自动恢复仍默认关闭。
- 反馈问题前可预览并复制诊断报告。报告排除设备实例号、路径、程序名和恢复记录，不会自动上传。

运行 **BravoDeck-Windows-x64-Setup.exe**，核对原安装位置后点击「更新」。便携版用户请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.3.0/docs/QuickStart.md) · [兼容性记录](https://github.com/WenqiOfficial/BravoDeck/blob/v0.3.0/docs/hardware.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.2.2...v0.3.0)
