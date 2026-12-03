# 开发、测试与发布

## 日常维护：GitHub

源码维护、测试、签名和发布均可在 GitHub 完成，本机源码无需日常同步，也不需要电脑在线。操作步骤见[通过 GitHub 更新和发布](GITHUB_RELEASE.md)。`Signed release` 使用 0.3.1 的固定发布证书。当前源码为 0.4.0 / 18，结果见 [0.4.0 验证记录](verification/v0.4.0.md)。

发布新版本时，先在 `main` 提交版本、源码清单与发布说明，再运行 `Signed release` 并勾选发布。只下载签名正式包时，不勾选发布。维护者需要独立备份密钥库、密码和别名。

下面的本机环境和命令仅供需要本地开发、设备调试或手动打包时使用。

## 可选本机文件

仓库保存源码、资源、固定依赖清单、构建脚本、测试与文档。

| 路径 | 用途 |
| --- | --- |
| `.gradle/`、`.kotlin/`、各模块 `build/` | 本机构建缓存和中间结果，不提交 |
| `.gradle/native-sources/` | 经哈希验证的原生源码下载缓存，可复用 |
| `.gradle/android-sdk-test/`、`.gradle/android-avd/` | 此工作区的模拟器环境，可复用，不属于发布内容 |
| `dist/<版本>/` | 本机整理后的 Release 附件，不提交 Git |
| `local.properties`、签名私钥 | 本机配置，不提交 |

## 可选本机构建验证

安装 JDK 17、Android SDK 35、Build Tools 35.0.0 以及 FFmpeg（含 ffprobe）后运行：

```powershell
.\gradlew.bat :app:testReleaseUnitTest :playback:mpv:testReleaseUnitTest :app:lintRelease :app:assembleRelease
.\gradlew.bat :app:assembleDebug :app:assembleDebugAndroidTest :playback:mpv:assembleDebugAndroidTest
```

默认只包含 ARM64。x86_64 模拟器需给相关命令增加 `'-PmpvAbis=arm64-v8a,x86_64'`；PowerShell 中需保留参数的引号。首次下载完成后可使用 `--offline`。

连接专用测试设备/模拟器后，可执行 `:playback:mpv:connectedDebugAndroidTest` 和 `:app:connectedDebugAndroidTest`。应用测试会写入测试连接、设置和观看历史，应使用独立测试环境。`Android checks` 只构建设备测试 APK，不运行模拟器。播放器回归所需的三小时低帧率 MP4/MKV 及短 VBR/音频样本由 `tools/generate_cache_fixtures.py` 自动生成到模块 build 目录，仅进入测试资源，不进入生产 APK 或 Git。PR 的 `Browser navigation regression` 工作流会另外在 Android 35 / x86_64 模拟器上运行 `BrowserReturnTest`，验证目录/视频返回时的列表位置、搜索筛选排序、断网返回、主动刷新和新浏览会话；同一模拟器工作流还运行 `CacheTimelineDeviceTest`，验证真实三小时 MP4/MKV 的原生解码、暂停期间完整落盘、全白条、断网两小时位置跳转及缓存重开。这不替代真实 NAS、大码率片源、硬件解码和用户设备回归。

## 播放与缓存

`PlayerEngine` 的时间单位为毫秒。Compose 通过播放器接口控制播放。连接配置由 Android Keystore 和 AES-GCM 加密，应用禁用系统备份。播放认证头保留在内存中，观看记录和缓存索引不保存认证头或签名直链。

视频和字幕通过监听 `127.0.0.1` 的逐文件随机路径转发给 mpv。OkHttp 校验 HTTPS 证书。媒体跨源跳转会移除认证、Cookie 和私有请求头，并禁止 HTTPS 降级。WebDAV 浏览限制在连接根目录内，目录 XML 响应上限为 4 MiB。

缓存保存在应用私有目录 `noBackupFilesDir/playback`。缓存身份由账号、连接、文件路径、大小和修改时间确定，前次未写完的块可以继续。历史记录命中本地索引时可直接恢复视频和字幕。后台下载从当前播放点连续读取，拖动后取消旧位置的下载。遇到忽略 Range 的源站，首次跳转到未缓存的位置仍需读取前面的字节。

MKV/WebM 使用 Cues 和 Cluster 建立可拖动时间范围。普通 MP4/M4V/MOV 使用样本表、关键帧时间和音视频依赖。分片 MP4 等未支持索引的容器使用 mpv 缓冲和实际播放观测。白条和「全片已缓存」由同一磁盘快照验证，部分块、已淘汰的块和仅位于片尾的缓存都不能证明全片完成。

## 进程重启后的缓存回归

使用相同证书签署应用 APK 和测试 APK，先通过 `adb install -r` 安装。以下为 PowerShell 命令；`adb` 必须指向目标测试设备：

```powershell
$runner = 'dev.davplayer.app.test/androidx.test.runner.AndroidJUnitRunner'
$testClass = 'dev.davplayer.app.ui.PersistentPlaybackTest'
adb shell am instrument -w -e class "$testClass#a_primeCacheThroughOpenListAndPersistHistory" $runner
adb shell am force-stop dev.davplayer.app
adb shell am instrument -w -e class "$testClass#b_reopenHistoryWithoutOpenListAfterProcessRestart" $runner
```

第一阶段完成后模拟 WebDAV/CDN 服务已关闭；第二阶段必须使用上一阶段保留的应用数据，检查离线历史播放、字幕和拖动。两个阶段分别输出 `OK (1 test)` 才算通过。普通整类运行可验证逻辑复用，但不能替代外部 force-stop 的进程重启验证。

`PlayerLayoutTest` 检查界面和缓存设置；mpv 模块的 Android 测试检查真实解码、GPU 画面、字幕、控制与持久缓存。测试样本在本机生成，不需要真实 NAS 凭据。

## 可选本机打包和发布附件

1. 更新 `app/build.gradle.kts` 中的版本号和递增的 versionCode，整理 `docs/releases/`、`docs/verification/` 和 README。
2. 使用维护者备份的固定发布密钥签署 Release。可在 Android Studio 的 Generate Signed Bundle / APK 中选择证书，或设置下方四个环境变量。私钥和密码不进入 Git 源码或公开 Release 附件。
3. 校验 APK 版本、ABI、`apksigner verify` 和 `zipalign -c -P 16 4`，将对外 APK 复制到 `dist/<版本>/`。
4. 更新 `SOURCES.md` 中的标签/附件名称，以及 `playback/mpv/native-sources.json` 的应用 release 字段；原生组件版本不变时保留既有 commit 和哈希。
5. 使用 Python 3.11+ 生成对应源码附件：

```powershell
python tools/package_native_sources.py --output dist/0.4.0/k-player-0.4.0-native-sources.zip
```

6. 对 APK 和源码 ZIP 生成 `SHA256SUMS.txt`，核验 ZIP 内每个原始源码归档与清单哈希一致。
7. 将源码提交到 GitHub，为对应提交创建版本标签和 Release，上传 APK、原生源码 ZIP 与校验文件。应用源码使用该标签自动生成的 Source code ZIP / tar.gz。

历史发布说明保留，不将失败日志、旧 APK、本机 SDK、Gradle 缓存或签名配置上传到代码仓库。当前版的实际测试结果见 [0.4.0 验证记录](verification/v0.4.0.md)。

## 本机固定 Release 签名

命令行签名需要同时设置以下环境变量，然后执行 `:app:assembleRelease`：

| 环境变量 | 内容 |
| --- | --- |
| `KPLAYER_KEYSTORE` | 固定发布密钥库的绝对路径 |
| `KPLAYER_STORE_PASSWORD` | 密钥库密码 |
| `KPLAYER_KEY_ALIAS` | 签名密钥别名 |
| `KPLAYER_KEY_PASSWORD` | 签名密钥密码 |

未设置 `KPLAYER_KEYSTORE` 时只生成 `app-release-unsigned.apk`，不会回退到 Debug 签名。Release 显式关闭 `debuggable`，关于页通过 `BuildConfig.DEBUG` 显示正式版。

0.3.1 开始使用专用的固定 K Player Release 密钥。旧 0.2.5 私钥目前未找到，0.3.0 的 CI 临时私钥也不可用；它们均无法直接覆盖升级到 0.3.1。请妥善备份新的密钥库、别名和密码，后续正式版必须沿用该密钥，不要在每次构建时重新生成。

`Android checks` 运行测试、Lint 和 Release/Debug 构建，分别提供未签名 Release 与调试测试产物。`Signed release` 通过 GitHub Actions 加密 Secret 使用同一固定密钥签署正式 APK，选择发布时自动创建新版本的标签与 Release。步骤见[通过 GitHub 更新和发布](GITHUB_RELEASE.md)，不需要本机源码或本机在线。
