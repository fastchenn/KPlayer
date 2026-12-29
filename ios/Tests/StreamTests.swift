import Foundation
import AVFoundation

@main struct StreamTests {
    @MainActor static func main() async throws {
        let library = try Library(name: "test", address: "http://127.0.0.1:\(CommandLine.arguments[1])/dav/", user: "test")
        let entries = try await library.list(library.root, password: "fixture")
        precondition(entries.count == 1 && entries[0].name == "test.wav")
        let source = Stream(library: library, url: entries[0].url, password: "fixture")
        defer { source.stop() }
        let item = source.item()
        let asset = item.asset
        let duration = try await asset.load(.duration)
        precondition(abs(duration.seconds - 20) < 0.05)
        let audio = try await asset.loadTracks(withMediaType: .audio)
        precondition(!audio.isEmpty)
        print("PASS: authenticated PROPFIND, ranged GET and AVFoundation audio metadata")
    }
}
