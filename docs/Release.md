## 多设备选择与断线保护

- 点击顶栏设备名，按短编号和驱动版本区分同名声卡。列表底部显示当前设备的输出、输入、电平、音量和格式选项。
- 拔出所选声卡后，面板等待原设备重连。想控制另一台时，直接在列表中选择。切换控制对象不会更改 Windows 默认输出。
- 录音端点消失时保留输入视图。设备变化会取消尚未确认的恢复操作。
- 多台 BRAVO-HD 同时连接时，底栏显示全局 ASIO 状态。偏好和预设只读，场景仅应用 Windows 共享输出。

本轮已在单台 SK02 上只读核对输出端点。多设备选择、断线与重连使用模拟设备验证，双机实测仍待完成。

## 升级

v0.5.1 用户可在齿轮菜单选择「检查更新」，点击「立即更新」打开安装向导。也可直接运行 **BravoDeck-Windows-x64-Setup.exe**，确认安装目录后点击「更新」。使用便携版时，请退出 BravoDeck 后解压 **BravoDeck-Windows-x64.zip** 覆盖原目录。无需重装 BRAVO-HD 驱动。

支持 Windows 10 2004 及以上 x64 系统。程序与安装器尚未签名，可用 **SHA256SUMS.txt** 核对文件。

[操作说明](https://github.com/WenqiOfficial/BravoDeck/blob/v0.6.0/docs/QuickStart.md) · [兼容性记录](https://github.com/WenqiOfficial/BravoDeck/blob/v0.6.0/docs/hardware.md) · [完整变更](https://github.com/WenqiOfficial/BravoDeck/compare/v0.5.1...v0.6.0)
