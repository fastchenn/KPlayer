# K Player · iOS 0.3.0 测试版

使用 UIKit 和 libmpv，支持 iOS / iPadOS 16.0 及以上的 ARM64 设备。应用标识为 `dev.davplayer.ios`，构建号 4。源代码在 [Portable/](Portable/)。

[iOS 0.3.0 预发布页](https://github.com/fastchenn/KPlayer/releases/tag/ios-v0.3.0) · [下载未签名 IPA](https://github.com/fastchenn/KPlayer/releases/download/ios-v0.3.0/KPlayer-iOS-0.3.0-preview.ipa) · [SHA256SUMS.txt](https://github.com/fastchenn/KPlayer/releases/download/ios-v0.3.0/SHA256SUMS.txt) · [构建与测试](https://github.com/fastchenn/KPlayer/actions/runs/52668436164)

原包未签名，需自行签名安装。若要沿用原连接和观看记录，请保持与上次相同的签名团队和应用标识，保留原应用数据。

[上一版 0.2.0 预发布页](https://github.com/fastchenn/KPlayer/releases/tag/ios-v0.2.0) · [Android 界面参照](https://github.com/fastchenn/KPlayer/tree/6718b91dca91f8c9316fcacc321089cd0a3eb03c/app/src/main/java/dev/davplayer/app/ui)

## 体验新版

1. **媒体库**。点「先逛逛示例媒体库」可离线查看文件夹、视频、字幕条目和播放页面。示例只预览界面，不会连接服务器或播放实际视频。右上角的文件夹图标可以从 iOS「文件」打开自己的视频。
2. **添加连接**。填写名称和完整 WebDAV 目录地址，匿名访问时用户名和密码均留空。保存后点连接卡片进入目录。连接菜单可编辑或移除配置。密码存入设备钥匙串。选择「仅本次连接」不会保存凭据、进度和持久视频缓存。请优先使用 HTTPS，HTTP 会明文传输账号和密码。目录服务需支持 PROPFIND 和 HTTP Range。
3. **浏览目录**。点路径里的「主页」「根目录」或任意祖先目录跳转，使用顶部搜索和刷新、全部 / 视频 / 文件夹筛选及名称排序。进入子目录后返回，原有列表位置、搜索和筛选保留。服务器没有提供大小时显示「大小未知」。
4. **最近**。已保存的连接最多保留 500 条本机观看记录，旧版最后一条续播记录会在读取时迁移。点卡片可续播或重新播放，点文件夹图标定位文件。删除单条记录和清空历史都不会删除服务器上的媒体。关闭「记住播放位置」后，从媒体库打开会从头播放，仍可在「最近」中选择续播。
5. **播放**。竖屏面板显示文件信息、播放时间、缓存速度和白条。全屏时点画面显示控件，横滑定位，长按临时 2 倍速。锁定后点画面，再按锁图标解锁。宽屏的传输控件居中，空间不足时分为两行。字幕、音轨、选集和倍速分别操作。
6. **字幕与缓存**。在同一 WebDAV 目录放置 `电影.mkv` 和 `电影.zh-Hans.ass` 后从目录开片。自动匹配 SRT、ASS、SSA、VTT，最多 8 份，每份不超过 4 MiB。本地文件可从字幕菜单手动导入。暂停时可继续预缓存。看到「全片已缓存」后，可退出播放器并在断网时从「最近」重开。
7. **设置**。调整硬解偏好、续播、缓存总容量和预缓存大小，查看已用空间或清除缓存。「修改首页文字」保留两行标题和说明文字的原有样式。

## 缓存怎样工作

默认媒体块容量 5 GiB，可设为 1、2、5、10、20、50 GiB。向前窗口可设 1、2、5 GiB 或不限，仍受总容量和文件结尾限制。视频按 2 MiB 分块，分段请求经过范围和长度校验，完整块原子写入，未完成块可用于后续续传。容量统计包含完整和未完成视频块，另有少量索引与字幕文件。iOS 存储紧张时可能清理缓存目录。

缓存按连接、URL、长度及服务器的 ETag 或 Last-Modified 隔离。服务器不提供版本标记时，下一次联网打开会重新取数。离线重开依赖本地记录和足够的缓存，部分缓存缺少媒体头、音轨或关键帧时仍需要网络。

普通 MP4/MOV 使用 FFmpeg 样本索引，Matroska/WebM 按 Cues 解析关键帧。只有启动数据和相关数据块都在时，才会标记相应范围。为了留出解码余量，部分缓存的白条可能比可用区间短。无可用索引的文件仅在所有块完整时显示整条。字幕另行加载，白条不表示字幕下载状态。

## 构建与验证

[构建脚本](../.github/workflows/ios-portable.yml) 在 GitHub Actions 的 Ubuntu 环境调用 Clang 和 LLD，通过固定提交的 Theos iPhoneOS 16.5 接口文件链接 iOS 公开框架。脚本验证 Mach-O 架构、目标平台、动态库、未签名状态、IPA 文件结构和 CRC。此分支保留的 `Sources/` 和 `build.sh` 是早期 SwiftUI 实验，不用于 0.3.0。

在安装 FFmpeg、libavformat-dev、libmpv-dev 和 C 编译器的 Linux 环境运行 `bash ios/Portable/test.sh`。布局测试覆盖 320–1366 点可用宽度、横竖屏及全屏切换时的按钮边界。媒体测试生成 12 秒的 MP4、MKV，检查索引和逐块缺失情况下的区间，另用主机 libmpv 通过自定义读取回调加载两种容器，分别叠加四种字幕并跳转到第 8、2、6 秒，比对播放时间和字幕文字。

上述测试不含 iOS 界面截图比对。需要实机验证 Metal 显示、VideoToolbox 是否命中、音画同步、中文字体、WebDAV 连接、重启后的磁盘读取和断网拖动。

## 代码和第三方组件

K Player 源码采用仓库根目录的 [GPL-3.0-or-later](../LICENSE)。第三方组件各自保留原有许可。构建使用 [MPVKit 1.1.1](https://github.com/mpvkit/MPVKit/tree/1.1.1) 的非 GPL 变体，包含 [mpv 0.42.0](https://github.com/mpv-player/mpv/tree/v0.42.0)、[FFmpeg 9.1](https://github.com/FFmpeg/FFmpeg/tree/n9.1)、[libass 0.17.5](https://github.com/libass/libass/tree/0.17.5)、[libplacebo](https://github.com/haasn/libplacebo) 和 [MoltenVK](https://github.com/KhronosGroup/MoltenVK) 等。详细版本、下载地址和 SHA-256 见 [frameworks.lock](Portable/frameworks.lock)，原生构建脚本和补丁见 [MPVKit 源码](https://github.com/mpvkit/MPVKit/tree/1.1.1/Sources)。


图标来自 [Google Material Icons](https://github.com/google/material-design-icons/tree/10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7)，遵循 [Apache 2.0 许可](Portable/MaterialIcons-LICENSE.txt)。构建时将 24 dp 源图标转换为 UIKit 模板图，颜色在显示时按界面主题设置。
