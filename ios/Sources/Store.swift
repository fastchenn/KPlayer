import SwiftUI
import Security

enum Vault {
    static func query(_ id: UUID) -> [String:Any] {
        [kSecClass as String: kSecClassGenericPassword,
         kSecAttrService as String: "dev.davplayer.ios.webdav",
         kSecAttrAccount as String: id.uuidString]
    }

    static func save(_ password: String, for id: UUID) throws {
        var q = query(id)
        q[kSecValueData as String] = Data(password.utf8)
        q[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
        guard SecItemAdd(q as CFDictionary, nil) == errSecSuccess else { throw DAVError.credential }
    }

    static func read(_ id: UUID) throws -> String {
        var q = query(id)
        q[kSecReturnData as String] = true
        var item: CFTypeRef?
        guard SecItemCopyMatching(q as CFDictionary, &item) == errSecSuccess, let data = item as? Data else {
            throw DAVError.credential
        }
        return String(decoding: data, as: UTF8.self)
    }

    static func remove(_ id: UUID) { SecItemDelete(query(id) as CFDictionary) }
}

struct Movie: Identifiable, Codable {
    let library: Library?
    let url: URL
    var id: String { (library?.id.uuidString ?? "file") + url.absoluteString }
}

struct Resume: Identifiable, Codable {
    let movie: Movie
    let played: Double
    let total: Double
    var id: String { movie.id }
}

final class Store: ObservableObject {
    @Published private(set) var libraries: [Library] = read("libraries")
    @Published private(set) var recent: [Resume] = read("recent")
    @Published var playing: Movie?
    private var temporary = [UUID:String]()

    private static func read<T: Decodable>(_ key: String) -> [T] {
        guard let bytes = UserDefaults.standard.data(forKey: key) else { return [] }
        return (try? JSONDecoder().decode([T].self, from: bytes)) ?? []
    }

    private func persist() {
        UserDefaults.standard.set(try? JSONEncoder().encode(libraries.filter { temporary[$0.id] == nil }), forKey: "libraries")
        UserDefaults.standard.set(try? JSONEncoder().encode(recent.filter { item in
            guard let id = item.movie.library?.id else { return false }
            return temporary[id] == nil
        }), forKey: "recent")
    }

    func connect(_ library: Library, password: String, remember: Bool) throws {
        if !remember { temporary[library.id] = password }
        else if !library.user.isEmpty { try Vault.save(password, for: library.id) }
        libraries.insert(library, at: 0)
        persist()
    }

    func password(_ library: Library) throws -> String {
        if library.user.isEmpty { return "" }
        if let value = temporary[library.id] { return value }
        return try Vault.read(library.id)
    }

    func forget(_ library: Library) {
        temporary.removeValue(forKey: library.id)
        Vault.remove(library.id)
        recent.removeAll { $0.movie.library?.id == library.id }
        libraries.removeAll { $0.id == library.id }
        persist()
    }

    func record(_ movie: Movie, played: Double, total: Double) {
        guard movie.library != nil, played.isFinite, total.isFinite, total > 0, played >= 0 else { return }
        recent.removeAll { $0.id == movie.id }
        if played >= 2 && played < total - 2 {
            recent.insert(Resume(movie: movie, played: played, total: total), at: 0)
        }
        recent = Array(recent.prefix(50))
        persist()
    }

    func clear() { recent.removeAll(); persist() }
}
