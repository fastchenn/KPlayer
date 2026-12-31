# K Player

K Player 是一款采用 libmpv 播放内核的中文视频播放器。连接 WebDAV 媒体库后，可以浏览文件夹、搜索视频、加载外挂字幕，并从上次观看的位置继续播放。

## 安卓版（Android）

<img align="right" src="app/src/main/res/drawable-nodpi/launcher_portrait.png" width="72" alt="K Player 安卓版图标">

**[下载 Android 0.4.2 APK](https://github.com/fastchenn/KPlayer/releases/download/v0.4.2/k-player-0.4.2-arm64.apk)** · [发布说明与签名信息](https://github.com/fastchenn/KPlayer/releases/tag/v0.4.2) · [SHA-256 校验](https://github.com/fastchenn/KPlayer/releases/download/v0.4.2/SHA256SUMS.txt)

适用于 **Android 8.0 及以上的 ARM64（arm64-v8a）设备**。下载已签名的 APK 后，在设备上打开安装。

- **媒体库**支持中文路径、当前目录搜索、筛选和自然排序。返回上级目录时保留列表位置和筛选条件。
- **播放**支持倍速、音轨切换、同目录选集和断点续播。播放器记住上次选定的倍速。全屏长按可临时切到 2 倍速，松手后恢复。还可以从观看记录定位到视频所在目录。
- **缓存**默认开启，进度条上的白色区段表示已确认保存在本机的可拖动范围。未缓存的部分仍需联网。

<details>
<summary>安卓升级、缓存设置与兼容范围</summary>

### 覆盖升级

0.3.1–0.4.1 正式版及使用同一签名证书的测试包可覆盖升级并保留应用数据。0.2.5 和 0.3.0 使用不同签名。若提示签名冲突，请保留原应用。卸载会清除连接、观看记录、设置和缓存。

### 缓存设置

缓存总容量默认上限为 5 GB，可在设置中调整或清除。「预缓存大小」可选 1 GB、2 GB、5 GB 或无上限（默认）。播放器从当前播放位置向后缓存，达到预缓存窗口、总容量限制或片尾时暂停预读。关闭缓存开关会保留已有文件。目前没有独立的离线媒体库。

### 兼容范围

- WebDAV 支持匿名和 Basic 认证，暂不支持 Digest、OAuth、客户端证书或自签名证书配置。
- 支持普通媒体文件，暂不支持 HLS、DASH、后台播放或画中画。
- 自动匹配同目录的 SRT、ASS、SSA 和 VTT 外挂字幕，支持语言后缀。暂不支持手动导入或 IDX/SUB。
- 首页示例媒体库仅供离线预览。

</details>

## iOS 版（iPhone 和 iPad）

<img align="right" src="https://raw.githubusercontent.com/fastchenn/KPlayer/ios-v1.0.0/ios/Portable/AppIcon.jpg" width="72" alt="K Player iOS 版图标">

**[下载 iOS 1.0.0 IPA](https://github.com/fastchenn/KPlayer/releases/download/ios-v1.0.0/KPlayer-iOS-1.0.0.ipa)** · [发布说明](https://github.com/fastchenn/KPlayer/releases/tag/ios-v1.0.0) · [SHA-256 校验](https://github.com/fastchenn/KPlayer/releases/download/ios-v1.0.0/SHA256SUMS.txt)

适用于 **iOS / iPadOS 16.0 及以上的 iPhone 和 iPad**。**IPA 未签名，需自行签名后侧载。** 校验文件对应签名前的原包。

- **本地与远程播放**支持 MKV、MP4 等格式。可以从系统「文件」打开本地视频，也可以连接 WebDAV 浏览媒体库。
- **播放控制**支持点按进度条跳转、拖动预览时间、全屏横滑定位、长按临时 2 倍速和锁定控件。
- **字幕与音轨**可在播放时切换。播放器自动匹配 WebDAV 同目录的 SRT、ASS、SSA 和 VTT 字幕，也可以从「文件」手动导入。
- **离线续播**适用于已保存的 WebDAV 连接。开启播放缓存后，等到出现「全片已缓存」，即可断网从「最近」重新打开视频。

从测试版升级时，建议使用原签名团队和相同的应用标识覆盖安装，以保留连接和观看记录。原始应用标识为 `dev.davplayer.ios`。详见 [iOS 使用说明](https://github.com/fastchenn/KPlayer/blob/ios-v1.0.0/ios/README.md)。

## 安卓版界面预览

<p align="center">
  <img src="https://cdn.nodeimage.com/i/tPXDSdmjJ59brosvkKdcX6VENHFJqMhL.webp" alt="K Player 安卓版界面截图">
</p>

![K Player 安卓版界面截图](https://cdn.nodeimage.com/i/3fv2QWBpDgsZE3nveYhdrybINpJLjYDt.webp)

![K Player 安卓版界面截图](https://cdn.nodeimage.com/i/Efl3XAAWafVkrGyzuoZoUCOa7E1btab4.webp)

![K Player 安卓版界面截图](https://cdn.nodeimage.com/i/366y0TDeaCMl5gCYy9KoAxzjVFUBFM5i.webp)

## 开发与发布

### Android

- `app/` 包含 Compose 界面、WebDAV 和观看记录。`playback/api/` 定义播放器接口，`playback/mpv/` 实现 libmpv 播放和持久缓存。
- 本地构建需要 JDK 17、Android SDK 35 和 Build Tools 35.0.0。生成测试媒体还需要 FFmpeg 和 ffprobe。详见[开发与测试](docs/DEVELOPMENT.md)。
- 正式发布通过 GitHub Actions 使用固定证书签名。参见[发布流程](docs/GITHUB_RELEASE.md)和 [0.4.2 验证记录](docs/verification/v0.4.2.md)。

### iOS / iPadOS

iOS 版使用 UIKit 和 libmpv。查看 [1.0.0 源码](https://github.com/fastchenn/KPlayer/tree/ios-v1.0.0/ios/Portable)、[构建与验证说明](https://github.com/fastchenn/KPlayer/blob/ios-v1.0.0/ios/README.md#构建与验证)和[开发分支](https://github.com/fastchenn/KPlayer/tree/ios/unsigned-preview)。

## 许可与源码

Copyright (C) 2026 fastchenn。应用源码采用 **GPL-3.0-or-later**，见 [LICENSE](LICENSE)。第三方组件保留各自许可。

- Android 的对应源码、依赖版本和重建入口见 [SOURCES.md](SOURCES.md)、[原生组件说明](playback/mpv/THIRD_PARTY_NOTICES.md)和[应用层组件说明](app/THIRD_PARTY_NOTICES.md)。
- iOS 的依赖版本、下载地址和校验值见 [frameworks.lock](https://github.com/fastchenn/KPlayer/blob/ios-v1.0.0/ios/Portable/frameworks.lock)，许可说明见 [iOS 第三方组件](https://github.com/fastchenn/KPlayer/blob/ios-v1.0.0/ios/README.md#代码和第三方组件)。
