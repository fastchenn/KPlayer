import Foundation

struct Library: Codable, Identifiable, Hashable {
    let id: UUID
    let name: String
    let root: URL
    let user: String

    init(name: String, address: String, user: String) throws {
        guard var c = URLComponents(string: address.trimmingCharacters(in: .whitespacesAndNewlines)),
              let host = c.host, !host.isEmpty, ["https","http"].contains(c.scheme?.lowercased() ?? ""),
              c.user == nil, c.password == nil, c.query == nil, c.fragment == nil,
              !user.contains(":"), Self.safe(c.percentEncodedPath) else { throw DAVError.address }
        if !c.percentEncodedPath.hasSuffix("/") { c.percentEncodedPath += "/" }
        guard let url = c.url else { throw DAVError.address }
        id = UUID()
        self.name = name.isEmpty ? host : name
        root = url
        self.user = user
    }

    private static func safe(_ path: String) -> Bool {
        path.split(separator: "/").allSatisfy {
            guard let decoded = $0.removingPercentEncoding else { return false }
            return decoded != "." && decoded != ".." && !decoded.contains("/") &&
                   !decoded.contains("\\") && !decoded.contains("\0")
        }
    }

    func contains(_ url: URL) -> Bool {
        guard let c = URLComponents(url: url, resolvingAgainstBaseURL: true),
              c.user == nil, c.password == nil, c.fragment == nil, c.query == nil,
              c.host?.lowercased() == root.host?.lowercased(), c.port == root.port,
              c.scheme?.lowercased() == root.scheme?.lowercased(), Self.safe(c.percentEncodedPath)
        else { return false }
        return url.pathComponents.filter { $0 != "/" }.starts(with: root.pathComponents.filter { $0 != "/" })
    }

    func request(_ url: URL, password: String) throws -> URLRequest {
        guard contains(url) else { throw DAVError.address }
        var req = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 25)
        if !user.isEmpty {
            req.setValue("Basic " + Data("\(user):\(password)".utf8).base64EncodedString(), forHTTPHeaderField: "Authorization")
        }
        req.setValue("identity", forHTTPHeaderField: "Accept-Encoding")
        return req
    }

    func list(_ url: URL, password: String) async throws -> [Entry] {
        var req = try request(url, password: password)
        req.httpMethod = "PROPFIND"
        req.setValue("1", forHTTPHeaderField: "Depth")
        req.setValue("application/xml; charset=utf-8", forHTTPHeaderField: "Content-Type")
        req.httpBody = Data(#"<?xml version="1.0" encoding="utf-8"?><d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/><d:getcontentlength/></d:prop></d:propfind>"#.utf8)
        let session = URLSession(configuration: noStorage(), delegate: StopRedirects(), delegateQueue: nil)
        defer { session.invalidateAndCancel() }
        let (bytes, response) = try await session.bytes(for: req)
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard status == 207 || status == 200 else { throw DAVError.http(status) }
        var xml = Data()
        for try await b in bytes {
            guard xml.count < 4194304 else { throw DAVError.large }
            xml.append(b)
        }
        try Task.checkCancellation()
        return try Listing(library: self, directory: url).parse(xml)
    }
}

func noStorage() -> URLSessionConfiguration {
    let c = URLSessionConfiguration.ephemeral
    c.urlCredentialStorage = nil
    c.httpCookieStorage = nil
    c.urlCache = nil
    return c
}

final class StopRedirects: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}

enum DAVError: LocalizedError {
    case address, xml, large, range, credential, http(Int)
    var errorDescription: String? {
        switch self {
        case .address: return "请填写完整的 WebDAV 目录地址，账号和密码请分开填写。"
        case .credential: return "无法读写钥匙串。请检查签名，或使用仅本次连接。"
        case .xml: return "没有收到有效的 WebDAV 目录，请检查地址。"
        case .large: return "目录响应超过 4 MB，请直接连接较小的子目录。"
        case .range: return "服务器未正确响应分段读取，请检查 Range 支持。"
        case .http(401), .http(403): return "访问被拒绝，请检查账号、密码和访问权限。"
        case .http(300...399): return "目录发生跳转，请直接填写最终 WebDAV 地址。"
        case .http(let code): return "服务器返回 HTTP \(code)。"
        }
    }
}

struct Entry: Identifiable, Hashable {
    let url: URL
    let folder: Bool
    let size: Int64?
    var id: URL { url }
    var name: String { url.lastPathComponent }
    var playable: Bool {
        ["mp4", "m4v", "mov", "mp3", "m4a", "aac", "wav", "aif", "aiff", "caf", "flac"].contains(url.pathExtension.lowercased())
    }
}

final class Listing: NSObject, XMLParserDelegate {
    private let library: Library
    private let directory: URL
    private var valid = false, folder = false, inResponse = false
    private var href = "", buffer = ""
    private var size: Int64?
    private var entries = [URL:Entry]()

    init(library: Library, directory: URL) {
        self.library = library
        self.directory = directory
    }

    func parse(_ data: Data) throws -> [Entry] {
        guard let xml = String(data: data, encoding: .utf8), !xml.contains("<!DOCTYPE") else { throw DAVError.xml }
        let parser = XMLParser(data: data)
        parser.shouldProcessNamespaces = true
        parser.shouldResolveExternalEntities = false
        parser.delegate = self
        guard parser.parse(), valid else { throw DAVError.xml }
        return entries.values.sorted {
            if $0.folder != $1.folder { return $0.folder }
            return $0.name.localizedStandardCompare($1.name) == .orderedAscending
        }
    }

    func parser(_ parser: XMLParser, didStartElement elementName: String, namespaceURI: String?,
                qualifiedName qName: String?, attributes attributeDict: [String : String] = [:]) {
        buffer = ""
        switch elementName {
        case "multistatus": valid = true
        case "response": href = ""; folder = false; size = nil; inResponse = true
        case "collection": folder = true
        default: break
        }
    }

    func parser(_ parser: XMLParser, foundCharacters string: String) { buffer += string }
    func parser(_ parser: XMLParser, foundCDATA CDATABlock: Data) { buffer += String(decoding: CDATABlock, as: UTF8.self) }

    func parser(_ parser: XMLParser, didEndElement elementName: String, namespaceURI: String?, qualifiedName qName: String?) {
        guard inResponse else { return }
        let value = buffer.trimmingCharacters(in: .whitespacesAndNewlines)
        switch elementName {
        case "href": if href.isEmpty { href = value }
        case "getcontentlength": size = Int64(value)
        case "response":
            inResponse = false
            guard !href.isEmpty, let item = URL(string: href, relativeTo: directory)?.absoluteURL,
                  library.contains(item) else { return }
            let parent = directory.pathComponents.filter { $0 != "/" }
            let path = item.pathComponents.filter { $0 != "/" }
            guard path.count == parent.count + 1, path.starts(with: parent) else { return }
            let isDir = folder || item.hasDirectoryPath
            let url = isDir && !item.hasDirectoryPath ? item.appendingPathComponent("", isDirectory: true) : item
            entries[url] = Entry(url: url, folder: isDir, size: size)
        default: break
        }
    }
}

struct ByteSpan {
    let start: Int64
    let end: Int64
    let total: Int64
    init?(_ header: String, from: Int64) {
        let values = header.lowercased().split(whereSeparator: { " -/".contains($0) })
        guard values.count == 4, values[0] == "bytes", let a = Int64(values[1]),
              let b = Int64(values[2]), let n = Int64(values[3]), a == from, a >= 0, a <= b, b < n else { return nil }
        start = a; end = b; total = n
    }
}
