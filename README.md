<p align="center"><img src="assets/logo.png" width="80" alt="景序"></p>

<h1 align="center">景序 · StillTray</h1>

<p align="center">喜欢的图片放在一起，想看的那一组随时切换。</p>
<p align="center"><a href="https://github.com/Ggx21/StillTray/releases/tag/v0.1.0-preview.1">下载 Windows x64 预览版</a> · <a href="README.en.md">English</a> · <a href="LICENSE">MIT</a> · <a href="https://github.com/Ggx21/StillTray/actions/workflows/windows.yml">构建与测试</a></p>

景序是一个 Windows 静态壁纸轮播工具。用你喜欢的应用找图，照常把原图放在一个文件夹里。打开景序，把图分到「风景」「人物」或自己的分组。右键任务栏托盘图标，选中一个组，两块屏幕就能一起换到这个主题。

![景序的图库窗口。左侧是分组，右侧是可多选的图片，左下方显示正在播放的组和切换间隔。](assets/library-zh.png)

图中的示例插画由 [tools/art.py](tools/art.py) 生成。程序首次打开时会请你选择自己的图片文件夹。

## 开始使用

1. 从[预览版发布页](https://github.com/Ggx21/StillTray/releases/tag/v0.1.0-preview.1)下载 Windows x64 压缩包，解压后运行 `StillTray.exe`。无需安装。首次启动保持暂停。
2. 选择本地图片文件夹。使用 Wallhaven 时，可以直接选择它的「图片壁纸文件夹」。首次选定图库会建立「风景」和「人物」两个空组。
3. 逐张点击图片，或按住 Shift 连选。点「加入分组」选择已有分组，也可以用左侧的「＋」新建分组。每张图可以属于多个组，原图始终留在原处。
4. 如果已有别的程序在轮播，先关闭它的定时切换。Wallhaven 的开关在「壁纸设置 → 定时切换 → 关闭」。然后在景序左侧选组，点「播放这组」并确认。
5. 关闭窗口后，程序留在系统托盘。右键图标可直接切组、暂停或退出。默认每 30 分钟换图，齿轮菜单可调整间隔和顺序。

**浏览和播放可以分开。** 左侧选组只改变你正在浏览的内容。要让桌面跟着切组，请点「播放这组」、使用托盘菜单，或开启分组热键。

## 日常操作

| 你想做的事 | 操作 |
| --- | --- |
| 随时切组 | 在设置里开启分组热键，用 `Ctrl+Alt+1` 到 `Ctrl+Alt+9` 切换前九个自建分组。编号随分组顺序变化 |
| 给新图分组 | 在「未分组」里选择新下载的图片，按 Enter 选择目标组。必要时按 F5 刷新 |
| 移出、改名或删除分组 | 在组内选图按 Delete 可移出。右键组名可改名或删除分组。这些操作不会删除图片 |
| 批量选择 | `Ctrl+A` 全选，Shift 连选，Esc 清除选择，方向键和空格可逐张选择 |
| 恢复上次的桌面 | 在退出前用设置中的「恢复播放前的壁纸」。只恢复本次运行前的静态图片路径，原图和屏幕需要仍然可用 |

每个分组保存自己的播放进度。一次换图会覆盖所有已连接屏幕。图片数量够用时，各屏显示不同的图。组内图片不足时会复用同组图片。空组不会触发跨组补图。

## 数据与限制

- Windows 10/11 x64。读取所选文件夹第一层的 JPG、JPEG、PNG 和 BMP，跳过网络盘、重解析点、隐藏文件和离线占位文件。不同文件夹各自保存分组。
- 所有分组由用户管理。新增文件自动进入「未分组」。分组按文件名关联，重命名后需要重新分组，同名替换会继承原来的分组。
- 程序本身无需访问网络，不含更新器、遥测、浏览器或分类模型。缩略图只在内存中生成，收起窗口后释放。Windows 负责显示壁纸。
- `%LOCALAPPDATA%\StillTray\state.txt` 保存路径、文件名、分组和进度。备份或重置前先退出程序。公开反馈时请勿附上这个文件。
- 程序不会自行注册开机启动。若要登录后继续轮播，可将 `StillTray.exe --resume` 设为登录启动命令。它收进托盘，保留当前壁纸，经过一个播放间隔后从上次的分组和进度继续。分组不可用时保持暂停。`StillTray.exe --tray` 以暂停状态启动到托盘，`StillTray.exe --quit` 可退出现有实例。退出保留当前壁纸。
- 预览版尚未进行代码签名。发布页提供 SHA-256 校验值。可通过下面的命令自行构建。

## 从源码构建

需要 Visual Studio 2022 的「使用 C++ 的桌面开发」、Windows SDK 和 CMake 3.21 或更高版本。应用和测试仅使用标准 C++ 与 Windows 组件。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

输出为 `build\Release\StillTray.exe`。测试用模拟屏幕和离屏窗口，覆盖多屏分配、切组续播、失败回退、图片解码、配置读写和不同缩放比例下的操作。测试不会修改真实桌面。

[开发与验收说明](CONTRIBUTING.md) · [提交问题](https://github.com/Ggx21/StillTray/issues) · [MIT 许可证](LICENSE)
