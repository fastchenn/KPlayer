import SwiftUI
import UniformTypeIdentifiers

private let mint = Color(red: 0.65, green: 0.90, blue: 0.80)
private let background = Color(red: 0.06, green: 0.09, blue: 0.085)
private let panel = Color(red: 0.11, green: 0.15, blue: 0.14)

@main struct KPlayerApp: App {
    @StateObject private var store = Store()
    var body: some Scene {
        WindowGroup {
            Home()
                .fullScreenCover(item: $store.playing) { movie in Player(movie: movie) }
                .environmentObject(store)
                .preferredColorScheme(.dark)
                .tint(mint)
        }
    }
}

private struct Tile: View {
    let icon: String
    var body: some View {
        Image(systemName: icon).font(.title3).foregroundColor(mint)
            .frame(width: 44, height: 44)
            .background(mint.opacity(0.11), in: RoundedRectangle(cornerRadius: 13))
    }
}

private struct Home: View {
    @EnvironmentObject private var store: Store
    @State private var add = false
    @State private var pick = false
    @State private var clear = false
    @State private var deleting: Library?
    @State private var fileError = false
    var body: some View {
        NavigationStack {
            List {
                Section {
                    VStack(alignment: .leading, spacing: 20) {
                        Label("媒体库", systemImage: "play.square.stack.fill")
                            .font(.title2.bold()).foregroundColor(mint)
                        HStack(spacing: 10) {
                            Button { add = true } label: {
                                Label("添加 WebDAV", systemImage: "plus")
                                    .frame(maxWidth: .infinity, minHeight: 44)
                                    .background(mint, in: Capsule()).foregroundColor(background)
                            }
                            Button { pick = true } label: {
                                Label("本地文件", systemImage: "folder")
                                    .frame(maxWidth: .infinity, minHeight: 44)
                                    .background(.white.opacity(0.09), in: Capsule())
                            }
                        }.font(.subheadline.bold()).buttonStyle(.plain)
                    }.padding(.vertical, 12)
                }.listRowBackground(panel)
                if !store.recent.isEmpty {
                    Section {
                        ForEach(store.recent.prefix(5)) { r in
                            Button { store.playing = r.movie } label: {
                                HStack(spacing: 14) {
                                    Tile(icon: "play.fill")
                                    VStack(alignment: .leading, spacing: 7) {
                                        Text(r.movie.url.lastPathComponent).foregroundColor(.white).lineLimit(1)
                                        Text("\(r.movie.library?.name ?? "") · 已看 \(Int(100 * r.played / r.total))%")
                                            .font(.caption).foregroundColor(.secondary)
                                        ProgressView(value: r.played, total: r.total)
                                    }
                                }.padding(.vertical, 5)
                            }
                        }
                    } header: {
                        HStack { Text("继续观看"); Spacer(); Button("清空") { clear = true } }
                    }.listRowBackground(panel)
                }
                Section {
                    if store.libraries.isEmpty {
                        Text("添加 WebDAV 服务器来浏览视频，或从「文件」选择本机媒体。")
                            .font(.subheadline).foregroundColor(.secondary).padding(.vertical, 10)
                    }
                    ForEach(store.libraries) { library in
                        NavigationLink {
                            Browser(library: library, folder: library.root)
                        } label: {
                            HStack(spacing: 14) {
                                Tile(icon: "externaldrive.connected.to.line.below.fill")
                                VStack(alignment: .leading, spacing: 5) {
                                    Text(library.name).font(.headline)
                                    Text(library.root.host ?? "").foregroundColor(.secondary).font(.caption)
                                }
                            }.padding(.vertical, 6)
                        }.swipeActions {
                            Button("移除", role: .destructive) { deleting = library }
                        }
                    }
                } header: { Text("我的连接") } footer: {
                    Text("K Player  ·  iOS 预览版 0.1.0\n支持系统可解码的 MP4、M4V、MOV 及常见音频。")
                }.listRowBackground(panel)
            }
            .navigationTitle("K Player")
            .scrollContentBackground(.hidden).background(background)
            .sheet(isPresented: $add) { Connect() }
            .fileImporter(isPresented: $pick, allowedContentTypes: [.movie,.audio]) { result in
                switch result {
                case .success(let url): store.playing = Movie(library: nil, url: url)
                case .failure: fileError = true
                }
            }
            .alert("无法打开所选文件", isPresented: $fileError) { Button("知道了") {} }
            .confirmationDialog("清空所有观看记录？", isPresented: $clear, titleVisibility: .visible) {
                Button("清空", role: .destructive) { store.clear() }
            }
            .confirmationDialog("移除连接和相关观看记录？", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } }), titleVisibility: .visible, presenting: deleting) { library in
                Button("移除", role: .destructive) { store.forget(library) }
            }
        }
    }
}

private struct Connect: View {
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var name = ""
    @State private var address = ""
    @State private var user = ""
    @State private var password = ""
    @State private var remember = true
    @State private var busy = false
    @State private var message: String?
    @State private var attempt: Task<Void,Never>?

    var body: some View {
        NavigationStack {
            Form {
                Section("服务器") {
                    TextField("名称（可选）", text: $name)
                    TextField("https://nas.example.com/dav/", text: $address).keyboardType(.URL)
                }
                Section {
                    TextField("用户名（匿名访问请留空）", text: $user).textContentType(.username)
                    SecureField("密码", text: $password).textContentType(.password)
                    Toggle("记住连接", isOn: $remember)
                } footer: {
                    Text(remember ? "密码仅存于此设备的钥匙串。" : "退出应用后不保留此连接和观看记录。")
                }
                if address.lowercased().hasPrefix("http://") {
                    Text("HTTP 会明文发送账号和密码。仅在可信局域网使用，建议改用 HTTPS。").foregroundColor(.orange)
                }
                if let message { Text(message).foregroundColor(.orange) }
                Button {
                    busy = true; message = nil
                    attempt = Task {
                        defer { busy = false }
                        do {
                            let dav = try Library(name: name, address: address, user: user)
                            _ = try await dav.list(dav.root, password: password)
                            try Task.checkCancellation()
                            try store.connect(dav, password: password, remember: remember)
                            dismiss()
                        } catch { if !Task.isCancelled { message = error.localizedDescription } }
                    }
                } label: {
                    if busy { ProgressView() } else { Text("验证并连接").bold() }
                }.disabled(address.isEmpty)
            }
            .disabled(busy).textInputAutocapitalization(.never).autocorrectionDisabled()
            .navigationTitle("添加 WebDAV").navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .cancellationAction) { Button("取消") { dismiss() } } }
            .onDisappear { attempt?.cancel() }
        }
    }
}

private struct Browser: View {
    @EnvironmentObject private var store: Store
    let library: Library
    let folder: URL
    @State private var files = [Entry]()
    @State private var search = ""
    @State private var message: String?
    @State private var busy = false
    @State private var loaded = false
    @State private var unsupported = false
    private var filtered: [Entry] { files.filter { search.isEmpty || $0.name.localizedCaseInsensitiveContains(search) } }

    var body: some View {
        List {
            if let message {
                Text(message).foregroundColor(.orange)
                Button("重试") { Task { await load() } }
            } else if busy && files.isEmpty { ProgressView("正在读取目录") }
            else if filtered.isEmpty { Text(search.isEmpty ? "此目录为空" : "没有匹配项").foregroundColor(.secondary) }
            ForEach(filtered) { item in
                if item.folder {
                    NavigationLink {
                        Browser(library: library, folder: item.url)
                    } label: { row(item) }
                } else {
                    Button {
                        if item.playable { store.playing = Movie(library: library, url: item.url) }
                        else { unsupported = true }
                    } label: { row(item) }.buttonStyle(.plain)
                }
            }.listRowBackground(panel)
        }
        .navigationTitle(folder == library.root ? library.name : folder.lastPathComponent)
        .navigationBarTitleDisplayMode(.inline)
        .scrollContentBackground(.hidden).background(background)
        .searchable(text: $search, prompt: "搜索当前目录")
        .refreshable { await load() }
        .task { if !loaded { await load() } }
        .alert("此预览版暂不支持该格式", isPresented: $unsupported) { Button("知道了") {} }
    }

    private func row(_ item: Entry) -> some View {
        HStack(spacing: 12) {
            Tile(icon: item.folder ? "folder.fill" : (item.playable ? "play.rectangle.fill" : "doc"))
            VStack(alignment: .leading, spacing: 4) {
                Text(item.name).lineLimit(2).foregroundColor(item.folder || item.playable ? .white : .secondary)
                if !item.folder, let size = item.size {
                    Text(ByteCountFormatter.string(fromByteCount: size, countStyle: .file)).font(.caption).foregroundColor(.secondary)
                }
            }
            Spacer()
        }.padding(.vertical, 4).contentShape(Rectangle())
    }

    @MainActor private func load() async {
        guard !busy else { return }
        busy = true; message = nil
        defer { busy = false }
        do {
            files = try await library.list(folder, password: store.password(library))
            loaded = true
        } catch { if !Task.isCancelled { message = error.localizedDescription } }
    }
}
