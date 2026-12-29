import AVFoundation
import UniformTypeIdentifiers

// AVFoundation asks for metadata first and will issue new byte requests on seeks.
// All URLSession and resource-loader callbacks share the main queue.
final class Stream: NSObject, AVAssetResourceLoaderDelegate, URLSessionDataDelegate, @unchecked Sendable {
    private let library: Library
    private let url: URL
    private let password: String
    private lazy var session = URLSession(configuration: noStorage(), delegate: self, delegateQueue: .main)
    private var active: [Int: Transfer] = [:]
    private var stopped = false
    var onError: ((String) -> Void)?

    private final class Transfer {
        let loading: AVAssetResourceLoadingRequest
        let task: URLSessionDataTask
        let start: Int64
        var remaining: Int64 = 0
        init(_ loading: AVAssetResourceLoadingRequest, _ task: URLSessionDataTask, _ start: Int64) {
            self.loading = loading; self.task = task; self.start = start
        }
    }

    init(library: Library, url: URL, password: String) {
        self.library = library
        self.url = url
        self.password = password
    }

    func item() -> AVPlayerItem {
        let asset = AVURLAsset(url: URL(string: "kplayer://stream/media." + url.pathExtension.lowercased())!)
        asset.resourceLoader.setDelegate(self, queue: .main)
        return AVPlayerItem(asset: asset)
    }

    func stop() {
        stopped = true
        onError = nil
        session.invalidateAndCancel()
        active.removeAll()
    }

    func resourceLoader(_ resourceLoader: AVAssetResourceLoader, shouldWaitForLoadingOfRequestedResource loading: AVAssetResourceLoadingRequest) -> Bool {
        guard !stopped, var req = try? library.request(url, password: password) else { return false }
        let data = loading.dataRequest
        let start = max(data?.currentOffset ?? 0, data?.requestedOffset ?? 0)
        var range = "bytes=\(start)-"
        if loading.contentInformationRequest != nil {
            range += "\(start + 1)"
        } else if let d = data, !d.requestsAllDataToEndOfResource {
            range += "\(max(start, d.requestedOffset + Int64(d.requestedLength) - 1))"
        }
        req.setValue(range, forHTTPHeaderField: "Range")
        let task = session.dataTask(with: req)
        active[task.taskIdentifier] = Transfer(loading, task, start)
        task.resume()
        return true
    }

    func resourceLoader(_ resourceLoader: AVAssetResourceLoader, didCancel loading: AVAssetResourceLoadingRequest) {
        guard let pair = active.first(where: { $0.value.loading === loading }) else { return }
        active.removeValue(forKey: pair.key)?.task.cancel()
    }

    private func finish(_ id: Int, _ error: Error? = nil) {
        guard let t = active.removeValue(forKey: id) else { return }
        t.task.cancel()
        guard !t.loading.isCancelled else { return }
        if let error {
            t.loading.finishLoading(with: error)
            onError?(error.localizedDescription)
        } else {
            t.loading.finishLoading()
        }
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        // Recreate the request without credentials for signed HTTPS CDN links.
        guard let destination = request.url, destination.user == nil, destination.password == nil,
              destination.scheme?.lowercased() == "https" || library.contains(destination) else {
            completionHandler(nil); return
        }
        var next = URLRequest(url: destination, timeoutInterval: 25)
        if library.contains(destination), let previous = task.currentRequest?.url, library.contains(previous) {
            next.setValue(task.currentRequest?.value(forHTTPHeaderField: "Authorization"), forHTTPHeaderField: "Authorization")
        }
        next.setValue(task.originalRequest?.value(forHTTPHeaderField: "Range"), forHTTPHeaderField: "Range")
        next.setValue("identity", forHTTPHeaderField: "Accept-Encoding")
        completionHandler(next)
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse,
                    completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
        let id = dataTask.taskIdentifier
        guard let t = active[id], let http = response as? HTTPURLResponse else { completionHandler(.cancel); return }
        guard http.statusCode == 206, let range = http.value(forHTTPHeaderField: "Content-Range"),
              let span = ByteSpan(range, from: t.start) else {
            completionHandler(.cancel)
            finish(id, http.statusCode >= 400 ? DAVError.http(http.statusCode) : DAVError.range)
            return
        }
        if let info = t.loading.contentInformationRequest {
            info.contentLength = span.total
            info.contentType = UTType(filenameExtension: url.pathExtension)?.identifier
            info.isByteRangeAccessSupported = true
            completionHandler(.cancel)
            finish(id)
            return
        }
        guard let data = t.loading.dataRequest else { completionHandler(.cancel); finish(id); return }
        let end = data.requestsAllDataToEndOfResource ? span.total : min(span.total, data.requestedOffset + Int64(data.requestedLength))
        t.remaining = end - t.start
        completionHandler(.allow)
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive data: Data) {
        guard let t = active[dataTask.taskIdentifier], t.remaining > 0 else { return }
        let amount = min(data.count, Int(t.remaining))
        t.remaining -= Int64(amount)
        t.loading.dataRequest?.respond(with: data.prefix(amount))
        if t.remaining == 0 { finish(dataTask.taskIdentifier) }
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        guard let t = active[task.taskIdentifier] else { return }
        if let error { finish(task.taskIdentifier, error) }
        else if t.remaining != 0 { finish(task.taskIdentifier, DAVError.range) }
        else { finish(task.taskIdentifier) }
    }
}
