## 更平滑的左右声道电平表

- 完整面板和 Mini Deck 保留原来的 45 段灯条、配色与刻度。读到峰值时立即点亮，随后按实际经过的时间回落。窗口短暂卡顿后，灯条会回到当前应有的位置。
- 峰值点保持 0.75 秒，再以比灯条更慢的速度回落。左右声道分别计算。
- 有信号时加快读取，只重画有变化的灯格。静默后降频，切换到其他页面时停止读取。

Windows 只返回上一个设备周期的峰值，极短的信号仍可能错过。SK02 在 ASIO 直出时继续使用翻板显示流信息。

## 升级

在齿轮菜单选择「检查更新」，点击「立即更新」打开安装向导。也可直接运行 **BravoDeck-Windows-x64-Setup.exe**，确认原安装目录后点击「更新」。便携版用户请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[电平表选型](https://github.com/WenqiOfficial/BravoDeck/blob/v0.6.1/docs/metering.md) · [操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.6.1/docs/QuickStart.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.6.0...v0.6.1)
