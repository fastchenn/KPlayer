# K Player · iOS 预览版 0.1.0

此分支单独构建适用于 iOS / iPadOS 16 及以上设备的 ARM64 IPA。应用标识为 `dev.davplayer.ios`。未使用 Android 发布证书，不含 Apple 签名和描述文件。

## UIKit 真机测试包

在 **iOS ARM64 portable build** 运行页下载 `KPlayer-iOS-0.1.0-preview.ipa`，或选择含校验文件的 ZIP。IPA 未签名，安装前请使用自己的 iOS 签名工具。适用于 iOS 16 及以上系统。这个版本以 UIKit 实现界面，使用系统播放器。它与下方的 SwiftUI 版本使用同一个应用标识，保存数据的格式不同，建议选用其中一个版本。

- 可从「本地文件」试播系统支持的 MP4、MOV、M4V 及常见音频。暂不支持 MKV、外挂字幕和持久媒体缓存。
- 「添加 WebDAV」支持匿名或 Basic 认证。请填写最终目录地址，服务器需要支持 PROPFIND 和 Range。建议使用 HTTPS。保存时凭据存入设备钥匙串，选择「仅本次连接」则不保存连接和历史记录。
- 点击目录进入，下拉刷新，顶部可搜索。已保存的连接可在首页继续最近一条远程播放记录。左滑可移除连接和记录。
- `Portable/` 是这个版本的源码。Linux 构建使用 Clang 和 LLD，通过工作流中固定提交的 Theos iPhoneOS 16.5 接口文件链接系统公开框架。安装包只包含本项目可执行文件、图标和 Info.plist。构建检查 Mach-O 架构、运行平台、动态库路径、签名状态及 ZIP 完整性，不代表真机测试。

## SwiftUI 版本试用

1. 在 GitHub Actions 的 **iOS unsigned preview** 成功运行页直接下载 IPA，或下载 **KPlayer-iOS-unsigned**。解压外层 ZIP，保留其中的 IPA 和 SHA256SUMS.txt。
2. 用自己的 iOS 签名工具为 IPA 签名后安装。要覆盖安装后续测试包并保留数据，请保持相同的签名团队和应用标识。
3. 打开「本地文件」选择系统支持的 MP4 试播。也可以选择「添加 WebDAV」，输入完整的目录地址和可选的 Basic 账号密码。服务器需支持 PROPFIND 和 HTTP Range，并返回正确的 Content-Range。目录重定向请直接填写最终地址。
4. 在目录内搜索、下拉刷新，点选视频播放。使用系统播放器的进度条、倍速及内嵌音轨和字幕菜单。关闭播放后可从首页继续观看。左滑连接可移除连接和相关记录。

建议使用受信任证书的 HTTPS 地址。局域网访问需允许系统授权。HTTP 不加密，部分地址会被系统拦截。开启「记住连接」会将密码存入设备钥匙串，服务器地址、账号名和观看进度存入应用偏好设置。取消后仅在当前进程保留该连接。历史记录最多保留 50 条，首页显示最近 5 条。本地文件没有持久访问授权，不保存进度。

## 功能边界

使用 SwiftUI、AVKit 和 AVFoundation。支持系统可解码的 MP4、M4V、MOV 及常见音频，具体编码取决于设备。此版没有移植 Android 的 libmpv、MKV、外挂字幕匹配、离线缓存和缓存白条。部分限速或限制 Range 长度的网关可能影响跳转。

## 构建

在安装 Xcode 的 Mac 上从仓库根目录执行 `bash ios/build.sh`。脚本使用系统 SDK 和 Swift 编译器，不读取签名凭据。生成 `ios/build/KPlayer-iOS-0.1.0-unsigned.ipa`。源码遵循仓库根目录的 GPL-3.0-or-later 许可。
