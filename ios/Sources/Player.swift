import SwiftUI
import AVKit

private struct SystemPlayer: UIViewControllerRepresentable {
    let player: AVPlayer
    func makeUIViewController(context: Context) -> AVPlayerViewController {
        let view = AVPlayerViewController()
        view.player = player
        view.allowsPictureInPicturePlayback = false
        view.speeds = AVPlaybackSpeed.systemDefaultSpeeds
        return view
    }
    func updateUIViewController(_ uiViewController: AVPlayerViewController, context: Context) {}
}

struct Player: View {
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @Environment(\.scenePhase) private var phase
    let movie: Movie
    @State private var player = AVPlayer()
    @State private var stream: Stream?
    @State private var observation: NSKeyValueObservation?
    @State private var timer: Any?
    @State private var scoped = false
    @State private var message: String?
    @State private var started = false

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            if let message {
                VStack(spacing: 18) {
                    Image(systemName: "exclamationmark.circle").font(.largeTitle)
                    Text(message).multilineTextAlignment(.center)
                    Button("重试") { stop(); start() }.buttonStyle(.borderedProminent)
                }.padding(32)
            } else {
                SystemPlayer(player: player)
            }
        }
        .safeAreaInset(edge: .top) {
            HStack {
                Button { dismiss() } label: {
                    Image(systemName: "chevron.down").frame(width: 44, height: 44)
                }.accessibilityLabel("关闭播放")
                Text(movie.url.lastPathComponent).font(.subheadline.bold()).lineLimit(1)
                Spacer()
            }.padding(.horizontal, 8).background(.black)
        }
        .onAppear { start() }
        .onDisappear { stop() }
        .onChange(of: phase) { if $0 == .background { player.pause(); save() } }
    }

    private func start() {
        guard !started else { return }
        message = nil
        let item: AVPlayerItem
        if let library = movie.library {
            do {
                let source = Stream(library: library, url: movie.url, password: try store.password(library))
                source.onError = { text in if player.currentItem?.status != .readyToPlay { message = text } }
                stream = source
                item = source.item()
            } catch { message = error.localizedDescription; return }
        } else {
            scoped = movie.url.startAccessingSecurityScopedResource()
            item = AVPlayerItem(url: movie.url)
        }
        started = true
        let audio = AVAudioSession.sharedInstance()
        try? audio.setCategory(.playback, mode: .moviePlayback)
        try? audio.setActive(true)
        let resume = store.recent.first(where: { $0.id == movie.id })?.played ?? 0
        observation = item.observe(\.status, options: [.new]) { observed, _ in
            DispatchQueue.main.async {
                guard player.currentItem === observed else { return }
                switch observed.status {
                case .readyToPlay:
                    message = nil
                    if resume > 0 && resume < observed.duration.seconds - 2 {
                        player.seek(to: CMTime(seconds: resume, preferredTimescale: 600))
                    }
                    player.play()
                case .failed:
                    if message == nil { message = "无法播放，请检查网络、文件编码及服务器是否支持分段读取。" }
                default: break
                }
            }
        }
        player.replaceCurrentItem(with: item)
        timer = player.addPeriodicTimeObserver(forInterval: CMTime(seconds: 5, preferredTimescale: 1), queue: .main) { _ in
            save()
        }
    }

    private func save() {
        guard let item = player.currentItem, item.status == .readyToPlay, item.currentTime().seconds >= 2 else { return }
        store.record(movie, played: item.currentTime().seconds, total: item.duration.seconds)
    }

    private func stop() {
        player.pause()
        save()
        if let timer { player.removeTimeObserver(timer) }
        timer = nil
        observation?.invalidate()
        observation = nil
        player.replaceCurrentItem(with: nil)
        stream?.stop()
        stream = nil
        if scoped { movie.url.stopAccessingSecurityScopedResource(); scoped = false }
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
        started = false
    }
}
