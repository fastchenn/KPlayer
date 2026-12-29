import Foundation

@main struct DAVTests {
    static func main() throws {
        let dav = try Library(name: "家", address: "https://nas.local/dav", user: "kai")
        precondition(dav.root.absoluteString == "https://nas.local/dav/")
        let request = try dav.request(dav.root, password: "测试")
        precondition(request.value(forHTTPHeaderField: "Authorization") == "Basic " + Data("kai:测试".utf8).base64EncodedString())
        for address in ["https://nas.local/dav2/a","http://nas.local/dav/a","https://nas.local:81/dav/a",
                        "https://nas.local/dav/%2E%2E/a","https://nas.local/dav/a%2Fb","https://user@nas.local/dav/a",
                        "https://nas.local/dav/a?token=1", "https://other.local/dav/a"] {
            precondition((try? dav.request(URL(string: address)!, password: "demo")) == nil, address)
        }
        let anonymous = try Library(name: "", address: "https://example.com/", user: "")
        let anonRequest = try anonymous.request(anonymous.root, password: "")
        precondition(anonRequest.value(forHTTPHeaderField: "Authorization") == nil)
        let xml = """
        <D:multistatus xmlns:D="DAV:">
          <D:response><D:href>/dav/</D:href></D:response>
          <D:response><D:href>/dav/%E5%89%A7</D:href><D:propstat><D:prop><D:resourcetype><D:collection/></D:resourcetype></D:prop></D:propstat></D:response>
          <D:response><D:href>video10.mp4</D:href></D:response>
          <D:response><D:href>/dav/video2.mp4</D:href><D:getcontentlength>8192</D:getcontentlength></D:response>
          <D:response><D:href>https://evil.invalid/dav/movie.mp4</D:href></D:response>
          <D:response><D:href>/dav/deeper/other.mp4</D:href></D:response>
          <D:response><D:href>/dav/video10.mp4</D:href></D:response>
        </D:multistatus>
        """
        let items = try Listing(library: dav, directory: dav.root).parse(Data(xml.utf8))
        precondition(items.map(\.name) == ["剧","video2.mp4","video10.mp4"])
        precondition(items[0].folder && items[0].url.hasDirectoryPath && items[1].size == 8192)
        for bad in ["<html/>", "<!DOCTYPE x><multistatus/>", "<multistatus>"] {
            precondition((try? Listing(library: dav, directory: dav.root).parse(Data(bad.utf8))) == nil)
        }
        precondition(ByteSpan("bytes 23-56/124", from: 23)?.total == 124)
        precondition(ByteSpan("bytes 22-56/124", from: 23) == nil)
        precondition(ByteSpan("bytes 0-90/90", from: 0) == nil)
        print("PASS: WebDAV credentials, root isolation, XML, sorting, byte ranges")
    }
}
