# 维护和发布

## 版本管理

CMakeLists.txt 中的 project 版本是唯一版本来源。维护者更新版本时同步撰写 CHANGELOG.md、docs/Release.md 和硬件兼容性变化。运行 README 中的 Release 构建和打包命令。打包脚本从 EXE 读取版本，标签必须与它一致。

主分支推送、拉取请求和手动工作流会编译并生成可下载的构建产物。确认主分支构建通过后，在目标提交创建形如 v0.1.0 的带说明标签并推送。标签工作流重新编译，发布任务复用该次构建的产物，创建草稿并逐一比较 GitHub 文件摘要。全部匹配后发布。失败时查日志并重跑，已公开版本使用新标签更新。

## 设备支持

配置 CMake 后可在不连接声卡的情况下运行设备选择回归测试。测试覆盖多台同名设备、首选设备离线、PnP 字母大小写和截断的实例 ID。Windows CI 会在打包前运行同一组检查。

```powershell
cmake --build build --config Release --target device_selection_tests
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

先收集设备型号、音频接口 VID/PID、驱动服务、ASIO 版本和原厂面板可见项目。共享格式按设备查询。新增硬件时优先复用设备枚举及端点绑定。恢复操作应精确到设备实例，USB 重置还需核对端口。记录哪些功能实际运行过、哪些仅验证读数。

## 资源占用

在 Release 下以 `BravoDeck.exe --tray` 启动。等待初始化完成后查看进程 PrivateMemorySize64 与 WorkingSet64，除以 1048576 得到 MiB。分别记录仅托盘和展开面板两种情况。面板打开时要合计两个进程的私有内存。为避免计入安装器和设备恢复工具，在这些操作结束后再采样。开发机 Windows x64 上一次托盘采样为 1,708,032 字节私有提交及 11,456,512 字节工作集。

## 预览与协作

命令 `BravoDeck.exe --export-panel preview.png` 通过应用的绘制代码导出本机主面板。目标文件需为新文件。发布前核对可见设备名等信息。提交需求时写清影响场景、现有行为、期望结果和验收条件。优先修复误操作设备、无法播放及安装失败，再处理交互与兼容性增强。
