# 3DGSDownloader

Windows x64 原生桌面工具，自动识别影石 3D 时光舱和 Remy3D 公开分享链接，无需登录即可下载原文件。

*made with love by Haodawei.*

## 下载

[下载 Windows x64 预览版 v0.2.0-beta.1（ZIP）](https://github.com/davidhao2046/3DGSDownloader/releases/download/v0.2.0-beta.1/3DGSDownloader-0.2.0-beta.1-windows-x64.zip) · [版本记录与 SHA-256 校验值](https://github.com/davidhao2046/3DGSDownloader/releases)

完整解压后运行 `3DGSDownloader.exe`。包内包含 Skia 依赖和许可证。请安装最新版 [Microsoft Visual C++ v14 x64 运行库](https://aka.ms/vc14/vc_redist.x64.exe)及支持所需 Vulkan 扩展的显卡驱动。

**从 0.1 版升级**　新版能读取旧任务和偏好。旧版无法读取新版写入的 v4 任务记录。如需回退，请先退出程序并备份 `%LOCALAPPDATA%\3DGSDownloader\tasks.json`。

## 支持的分享链接

粘贴公开 HTTPS 链接即可自动识别平台。首次下载时，程序按下表勾选可用文件。

| 平台与链接 | 默认勾选 | 可选下载 |
| --- | --- | --- |
| 影石 3D 时光舱 · `app.insta360.com/3dspace/detail/…` | SOG 模型、相机数据 `cameras.json` | 体素 ZIP、效果视频 |
| Remy3D · `www.remy3d.cn/share/…` | `3DGS.sog`、`cameras.json`、初始视角 `3DGS.json` | 展示视频、场景视频、音频、封面、SPLAT，以及公开提供的点云和变换数据 |

两个平台分别记住上次确认下载时的勾选项，共用上次使用的保存目录。Remy3D 文件缺失（HTTP 404 或 410）时，程序跳过该文件并继续下载其余所选文件。全部所选文件都不可用时，任务会提示失败。

## 功能

- 一个分享链接对应一条任务，在列表中查看进度、展开资源和打开下载文件夹。
- 每条任务使用独立子文件夹，下载校验后发布，不覆盖已有文件。
- 自动保存任务列表和偏好，支持取消、重试以及补下载缺失文件。
- 提供命令行入口，便于解析链接、检查计划和下载文件。

## 界面预览

以下以影石任务为例。Remy3D 使用相同的任务列表和新建流程。

**任务列表** — 查看任务状态、文件数量和校验结果。

![任务列表：已完成的下载任务](docs/images/task-list.png)

**新建下载** — 粘贴公开分享链接，选择保存目录和下载内容。

![新建下载：分享链接、保存目录和下载内容](docs/images/new-download.png)

**资源详情** — 展开任务查看各文件的下载与校验状态，打开对应文件夹。

![资源详情：模型、相机数据、体素归档和效果视频](docs/images/task-resources.png)

## 使用

1. 点击「新建下载」，或在任务列表按 `Ctrl+V` 粘贴公开分享链接。
2. 通过「选择文件夹」选择保存位置，按需展开「下载内容」调整文件选择。
3. 点击「开始下载」。完成后，将鼠标移到任务行，点击文件夹按钮查看结果。

重启会恢复任务记录并检查已有文件，不会自动开始网络下载。更多操作见 [使用说明](docs/usage.md)。

## 运行与构建

目前支持 Windows x64。桌面界面需要支持 Vulkan 1.1 及相关扩展的显卡驱动，使用系统字体显示中文。

源码使用 C++20、Win32、自有控件、Skia 栅格绘制和 Vulkan 呈现，构建采用 CMake/Ninja/MSVC。仓库不包含可执行文件、下载资源或本机运行数据。

构建脚本从官方 NuGet 获取锁定版本的原生 Skia DLL，并校验包、DLL 和许可文件。依赖要求、构建命令和测试方式见 [构建说明](docs/building.md)；发布流程见 [发布说明](docs/releasing.md)。

## 当前范围

- 仅处理可公开访问的有效分享。来源页面变化可能影响解析。程序使用 Windows 当前用户的凭据加密保存 Remy3D 分享链接。换电脑或账户后请重新粘贴链接。
- 下载原文件，不提供格式转换、3D 预览或视频视角调整。
- 多任务串行下载；未完成文件重试时从头开始，暂不支持跨进程断点续传。
- 支持中文输入与键盘操作；完整无障碍支持和跨设备显示兼容性仍需完善。

## 开发与许可

模块边界和数据约束见 [架构说明](docs/architecture.md)，参与开发请阅读 [贡献指南](CONTRIBUTING.md)。提交问题时请附上程序版本、操作步骤和错误信息；分享日志前请移除私人链接及个人路径。

本项目代码采用 [MIT 许可证](LICENSE)。第三方组件保留各自的许可证，详见 [第三方声明](THIRD_PARTY_NOTICES.md)。
