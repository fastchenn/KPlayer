# K Player

K Player 是一款中文深色界面的安卓 WebDAV 视频播放器，使用 libmpv 播放内核。正式 APK 支持 **ARM64（arm64-v8a）**，最低 Android 8.0。

[下载 0.4.2 APK](https://github.com/fastchenn/KPlayer/releases/download/v0.4.2/k-player-0.4.2-arm64.apk) · [发布说明、签名和校验文件](https://github.com/fastchenn/KPlayer/releases/tag/v0.4.2)

0.3.1–0.4.1 及使用同一签名证书的测试包可覆盖升级并保留应用数据。0.2.5 和 0.3.0 使用不同签名。若提示签名冲突，请保留原应用，卸载会清除连接、观看记录、设置和缓存。

## 界面预览

<p align="center">
  <img src="https://cdn.nodeimage.com/i/tPXDSdmjJ59brosvkKdcX6VENHFJqMhL.webp" alt="K Player 界面截图">
</p>

![K Player 界面截图](https://cdn.nodeimage.com/i/3fv2QWBpDgsZE3nveYhdrybINpJLjYDt.webp)

![K Player 界面截图](https://cdn.nodeimage.com/i/Efl3XAAWafVkrGyzuoZoUCOa7E1btab4.webp)

![K Player 界面截图](https://cdn.nodeimage.com/i/366y0TDeaCMl5gCYy9KoAxzjVFUBFM5i.webp)

## 功能

- **WebDAV 媒体库**支持匿名或 Basic 认证、中文路径、当前目录搜索、筛选和自然排序。返回目录时恢复列表位置和筛选条件。
- **视频和音频播放**支持倍速、切换音轨和字幕、同目录选集。播放器记住上次选定的倍速。全屏长按可临时切到 2 倍速，松手后恢复原倍速。
- **外挂字幕**自动匹配同目录的 SRT、ASS、SSA 和 VTT 文件，支持语言后缀。
- **观看记录**支持断点续播，也能直接定位视频所在目录。首页的示例媒体库仅供离线预览。

## 播放缓存

缓存默认开启，共享容量上限为 5 GB，可在设置中调整或清除。「预缓存大小」可选 1 GB、2 GB、5 GB 或无上限（默认）。后台从当前播放位置往后缓存，达到预缓存窗口、总容量限制或片尾时等待。关闭缓存开关会保留已有文件。

进度条上的白色区段表示已确认保存在本机的可拖动范围。**未缓存的区域仍需联网**。目前没有独立的离线媒体库。

## 兼容范围

- 仅浏览当前目录。支持普通媒体文件，暂不支持 HLS、DASH、后台播放或画中画。
- WebDAV 认证支持匿名和 Basic。暂不支持 Digest、OAuth、客户端证书或自签名证书配置。
- 外挂字幕仅从当前目录自动匹配，暂不支持手动导入或 IDX/SUB。

## 开发与发布

- `app/` 包含 Compose 界面、WebDAV 和观看记录。`playback/api/` 定义播放器接口，`playback/mpv/` 实现 libmpv 播放和持久缓存。
- 本地构建需要 JDK 17、Android SDK 35 和 Build Tools 35.0.0。生成测试媒体还需要 FFmpeg 和 ffprobe。详见[开发与测试](docs/DEVELOPMENT.md)。
- 正式发布通过 GitHub Actions 使用固定证书签名。参见[发布流程](docs/GITHUB_RELEASE.md)和 [0.4.2 验证记录](docs/verification/v0.4.2.md)。

## 许可与源码

Copyright (C) 2026 fastchenn。应用源码采用 **GPL-3.0-or-later**，见 [LICENSE](LICENSE)。

对应源码、依赖版本和重建入口见 [SOURCES.md](SOURCES.md)。第三方组件保留各自许可，详见[原生组件说明](playback/mpv/THIRD_PARTY_NOTICES.md)和[应用层组件说明](app/THIRD_PARTY_NOTICES.md)。
