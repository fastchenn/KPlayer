# K Player · iOS 0.2.0 测试版

当前真机版本使用 UIKit 和 libmpv，源码在 [Portable/](Portable/)。目标为 iOS / iPadOS 16.0 及以上的 ARM64 设备。包名为 `dev.davplayer.ios`，构建号为 3。

[下载未签名 IPA](https://github.com/fastchenn/KPlayer/releases/download/ios-v0.2.0/KPlayer-iOS-0.2.0-preview.ipa) · [SHA-256 校验文件](https://github.com/fastchenn/KPlayer/releases/download/ios-v0.2.0/SHA256SUMS.txt) · [查看构建和测试](https://github.com/fastchenn/KPlayer/actions/runs/52655899170) · [该包的源码](https://github.com/fastchenn/KPlayer/tree/d73d82fce21a2ca46938c5613133278d42e43ef8/ios/Portable)

从 [iOS 预发布页](https://github.com/fastchenn/KPlayer/releases/tag/ios-v0.2.0) 下载原始 IPA 后，用自己的 iOS 签名工具签名。覆盖安装 0.1.0 时建议保持签名团队和应用标识一致。此包没有 Apple 证书或描述文件。

## 怎么试

1. 首页点「本地文件」打开 MKV 或 MP4。点画面呼出控制栏。全屏横滑定位，长按临时 2 倍速，松手恢复原速度。底部可切换倍速、音轨、字幕和同目录选集。选集需要从 WebDAV 目录进入。
2. 点「添加 WebDAV」填写最终目录地址，可匿名或用 Basic 认证。服务器需要支持 PROPFIND 和 HTTP Range。请优先使用 HTTPS。HTTP 会明文发送密码，某些地址还可能被系统拦截。保存连接时凭据写入设备钥匙串。临时连接不保存观看记录，也不把视频块写到持久缓存。
3. 在同一 WebDAV 目录放置 `电影.mkv` 和 `电影.zh-Hans.ass`，从目录打开影片。会载入同名或带点号后缀的 SRT、ASS、SSA、VTT，最多 8 份，每份不超过 4 MiB。可在字幕菜单切换、关闭或从「文件」导入。本地文件请手动导入字幕。
4. 用已保存的连接播片并观察进度条。白条按已写完的视频块和时间索引计算。绿色细线表示播放进度。暂停时预缓存可以继续。看到「全片已缓存」后，关闭播放器、断开网络，从「继续观看」重开并尝试跳转。首页仅保留一条未看完的远程记录。已看完的文件没有单独的离线入口。
5. 首页左上角可暂停缓存、选择总容量及向前预缓存大小或清除缓存。左滑连接会删除该连接和关联缓存。

## 缓存怎样工作

默认媒体块容量 5 GiB，可设为 1、2、5、10、20 GiB。向前窗口可设 1、2、5 GiB 或不限，仍受总容量和文件结尾限制。视频按 2 MiB 分块，分段请求经过范围和长度校验，完整块原子写入，未完成块可用于后续续传。容量统计包含完整和未完成视频块，另有少量索引与字幕文件。iOS 存储紧张时可能清理缓存目录。

缓存按连接、URL、长度及服务器的 ETag 或 Last-Modified 隔离。服务器不提供版本标记时，下一次联网打开会重新取数。离线重开依赖本地记录和足够的缓存，部分缓存缺少媒体头、音轨或关键帧时仍需要网络。

普通 MP4/MOV 使用 FFmpeg 样本索引，Matroska/WebM 按 Cues 解析关键帧。只有启动数据和相关数据块都在时，才会标记相应范围。为了留出解码余量，部分缓存的白条可能比可用区间短。无可用索引的文件仅在所有块完整时显示整条。字幕另行加载，白条不表示字幕下载状态。

## 构建与验证

[构建脚本](../.github/workflows/ios-portable.yml) 在 GitHub Actions 的 Ubuntu 环境调用 Clang 和 LLD，通过固定提交的 Theos iPhoneOS 16.5 接口文件链接 iOS 公开框架。脚本验证 Mach-O 架构、目标平台、动态库、未签名状态、IPA 文件结构和 CRC。此分支保留的 `Sources/` 和 `build.sh` 是早期 SwiftUI 实验，不用于 0.2.0。

在安装 FFmpeg、libavformat-dev、libmpv-dev 和 C 编译器的 Linux 环境运行 `bash ios/Portable/test.sh`。它生成 12 秒的 MP4、MKV，检查索引和逐块缺失情况下的区间，另用主机 libmpv 通过自定义读取回调加载两种容器，分别叠加四种字幕并跳转到第 8、2、6 秒，比对播放时间和字幕文字。

上述测试未运行 iPhone 界面。需要实机验证 Metal 显示、VideoToolbox 是否命中、音画同步、中文字体、WebDAV 连接、重启后的磁盘读取和断网拖动。

## 代码和第三方组件

K Player 源码采用仓库根目录的 [GPL-3.0-or-later](../LICENSE)。第三方组件各自保留原有许可。构建使用 [MPVKit 1.1.1](https://github.com/mpvkit/MPVKit/tree/1.1.1) 的非 GPL 变体，包含 [mpv 0.42.0](https://github.com/mpv-player/mpv/tree/v0.42.0)、[FFmpeg 9.1](https://github.com/FFmpeg/FFmpeg/tree/n9.1)、[libass 0.17.5](https://github.com/libass/libass/tree/0.17.5)、[libplacebo](https://github.com/haasn/libplacebo) 和 [MoltenVK](https://github.com/KhronosGroup/MoltenVK) 等。详细版本、下载地址和 SHA-256 见 [frameworks.lock](Portable/frameworks.lock)，原生构建脚本和补丁见 [MPVKit 源码](https://github.com/mpvkit/MPVKit/tree/1.1.1/Sources)。

