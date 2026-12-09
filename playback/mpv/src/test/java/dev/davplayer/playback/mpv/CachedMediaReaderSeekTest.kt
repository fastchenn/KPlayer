package dev.davplayer.playback.mpv

import dev.davplayer.playback.api.CachedTimeRange
import dev.davplayer.playback.api.PlaybackRequest
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.OutputStream
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import okhttp3.Protocol
import okhttp3.Request
import okhttp3.Response
import okhttp3.ResponseBody.Companion.toResponseBody
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class CachedMediaReaderSeekTest {
    @get:Rule val temporary = TemporaryFolder()
    private class HeadersGate {
        val started = CountDownLatch(1)
        val release = CountDownLatch(1)
    }
    private val nextHeaders = AtomicReference<HeadersGate?>()
    private val requestedRanges = LinkedBlockingQueue<String>()
    private var honorsRange = true
    private val block = PlaybackDiskCache.BLOCK_BYTES
    private val size = 8L * block
    private val fetcher = object : MediaFetcher {
        override fun <T> useResponse(method: String, headers: Map<String, String>, scope: MediaFetchScope?, read: (Response) -> T): T {
            nextHeaders.getAndSet(null)?.let { gate ->
                gate.started.countDown()
                check(gate.release.await(5, TimeUnit.SECONDS))
                if (scope?.cancelled == true) throw IOException("Cancelled before headers")
            }
            if (method == "HEAD") return Response.Builder()
                .request(Request.Builder().url("https://example.test/video").build())
                .protocol(Protocol.HTTP_1_1).code(200).message("OK")
                .header("Content-Length", size.toString()).body(ByteArray(0).toResponseBody()).build().use(read)
            val rangeHeader = headers.getValue("range")
            requestedRanges.add(rangeHeader)
            if (!honorsRange) {
                return Response.Builder().request(Request.Builder().url("https://example.test/video").build())
                    .protocol(Protocol.HTTP_1_1).code(200).message("OK")
                    .body(ByteArray(size.toInt()).toResponseBody()).build().use(read)
            }
            val range = rangeHeader.removePrefix("bytes=").split('-')
            val start = range[0].toLong()
            val end = range[1].toLong()
            val response = Response.Builder().request(Request.Builder().url("https://example.test/video").build())
                .protocol(Protocol.HTTP_1_1).code(206).message("Partial Content")
                .header("Content-Range", "bytes $start-$end/$size")
                .body(ByteArray((end - start + 1).toInt()).toResponseBody()).build()
            return response.use(read)
        }
    }
    private fun reader(cache: PlaybackDiskCache, knownSize: Boolean = true, precacheBytes: Long? = null) = CachedMediaReader(
        PlaybackRequest("video", "https://example.test/video.mp4", "video.mp4",
            sourceSizeBytes = size.takeIf { knownSize }, precacheBytes = precacheBytes),
        cache, fetcher, {}, { false },
    )

    @Test fun aProbeCanStopInsideTheDurablePrefixWithoutFetchingTheMissingSuffix() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val request = PlaybackRequest("video", "https://example.test/video.mp4", "video.mp4", sourceSizeBytes = size)
        reader(cache).use { reader ->
            reader.serve("HEAD", emptyMap(), ByteArrayOutputStream())
            val key = cache.readMedia(PlaybackDiskCache.namespace(request))!!.key
            val prefix = ByteArray(256 * 1024) { (it % 251).toByte() }
            cache.put(key, 0L, prefix, cache.generation())
            var headers = true
            var received = 0
            val from = 417
            val stopAfterFirstPacket = object : OutputStream() {
                override fun write(value: Int) = error("Expected a bulk response")
                override fun write(data: ByteArray, offset: Int, count: Int) {
                    if (headers) { headers = false; return }
                    assertArrayEquals(prefix.copyOfRange(from, from + count), data.copyOfRange(offset, offset + count))
                    received += count
                    throw IOException("Demuxer has enough bytes")
                }
            }
            reader.serve("GET", mapOf("range" to "bytes=$from-${block - 1}"), stopAfterFirstPacket)
            assertTrue(received in 1..65536)
            assertNull(requestedRanges.poll(250, TimeUnit.MILLISECONDS))
        }
    }

    @Test fun finitePrecacheWaitsAtItsLimitAndMovesWithPlaybackAndSeek() = verifyPrecache(true)

    @Test fun finitePrecacheDoesNotRedownloadThePrefixWhenTheServerIgnoresRange() = verifyPrecache(false)

    private fun verifyPrecache(honorsRange: Boolean) {
        this.honorsRange = honorsRange
        val cache = PlaybackDiskCache(temporary.newFolder())
        val limit = 2L * block
        fun awaitUsage(expected: Long) = runBlocking { withTimeout(6_000) { cache.usedBytes.first { it >= expected } } }
        fun consume(reader: CachedMediaReader, position: Long, bytes: Int) {
            var remaining = bytes
            var headers = true
            val output = object : OutputStream() {
                override fun write(value: Int) = error("Expected a bulk response")
                override fun write(source: ByteArray, offset: Int, count: Int) {
                    if (headers) {
                        headers = false
                        return
                    }
                    if (count > remaining) throw IOException("Demuxer stopped reading")
                    remaining -= count
                }
            }
            assertTrue(reader.serve("GET", mapOf("range" to "bytes=$position-"), output))
            assertEquals(0, remaining)
        }
        reader(cache, precacheBytes = limit).use { reader ->
            consume(reader, 0, 0)
            assertEquals("bytes=0-${limit - 1}", requestedRanges.poll(5, TimeUnit.SECONDS))
            assertEquals(limit, awaitUsage(limit))
            assertNull(requestedRanges.poll(250, TimeUnit.MILLISECONDS))

            consume(reader, 0, block)
            if (honorsRange)
                assertEquals("bytes=$limit-${limit + block - 1}", requestedRanges.poll(5, TimeUnit.SECONDS))
            assertEquals(limit + block, awaitUsage(limit + block))
            assertNull(requestedRanges.poll(250, TimeUnit.MILLISECONDS))

            reader.prepareSeek()
            val target = 5L * block
            consume(reader, target, 0)
            assertEquals("bytes=$target-${target + limit - 1}", requestedRanges.poll(5, TimeUnit.SECONDS))
            val expected = if (honorsRange) 5L * block else target + limit
            assertEquals(expected, awaitUsage(expected))
            assertNull(requestedRanges.poll(250, TimeUnit.MILLISECONDS))
        }
    }

    @Test fun repeatedSeeksBeforeHeadersDoNotFallBackOrDisableNewWhiteBars() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val worker = Executors.newSingleThreadExecutor()
        val ranges = mutableListOf<CachedTimeRange>()
        try { reader(cache).use { reader ->
            repeat(4) { attempt ->
                val gate = HeadersGate()
                nextHeaders.set(gate)
                val oldPosition = attempt * 2L * block
                val pending = worker.submit<Boolean> {
                    reader.serve("GET", mapOf("range" to "bytes=$oldPosition-${oldPosition + 3}"), ByteArrayOutputStream())
                }
                try {
                    assertTrue("Old request must be waiting for headers", gate.started.await(5, TimeUnit.SECONDS))
                    reader.prepareSeek()
                    val handled = pending.get(5, TimeUnit.SECONDS)
                    // LoopbackMediaSource treats false as an uncached fallback and disables timeline reporting.
                    if (!handled) reader.bypassed()
                    assertTrue("A superseded request must not fall back to an uncached stream", handled)
                    assertTrue(reader.timelineSnapshot().eligible)
                } finally { gate.release.countDown() }
                val position = oldPosition + block
                assertTrue(reader.serve("GET", mapOf("range" to "bytes=$position-${position + 3}"), ByteArrayOutputStream()))
                ranges.add(CachedTimeRange(attempt * 20_000L + 10_000, attempt * 20_000L + 12_000))
                assertEquals("New cached ranges must keep appearing after every seek", ranges,
                    reader.timelineState(ranges, 160_000)?.ranges.orEmpty())
            }
        } } finally { worker.shutdownNow() }
    }

    @Test fun replacingAReadAheadWithinOneSeekDoesNotFallBack() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val worker = Executors.newFixedThreadPool(2)
        val gate = HeadersGate()
        try { reader(cache).use { reader ->
            nextHeaders.set(gate)
            val old = worker.submit<Boolean> {
                reader.serve("GET", mapOf("range" to "bytes=0-"), ByteArrayOutputStream())
            }
            assertTrue(gate.started.await(5, TimeUnit.SECONDS))
            val replacement = worker.submit<Boolean> {
                reader.serve("GET", mapOf("range" to "bytes=${7L * block}-"), ByteArrayOutputStream())
            }
            try {
                assertTrue("Superseding an internal byte request must not trigger an uncached fallback", old.get(5, TimeUnit.SECONDS))
            } finally { gate.release.countDown() }
            assertTrue(replacement.get(5, TimeUnit.SECONDS))
            assertTrue(reader.timelineSnapshot().eligible)
            val ranges = listOf(CachedTimeRange(140_000, 160_000))
            assertEquals(ranges, reader.timelineState(ranges, 160_000)?.ranges.orEmpty())
        } } finally { gate.release.countDown(); worker.shutdownNow() }
    }

    @Test fun seekDuringMetadataProbeCannotStartAnOldPositionInTheNewEpoch() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val worker = Executors.newSingleThreadExecutor()
        val gate = HeadersGate()
        try { reader(cache, knownSize = false).use { reader ->
            nextHeaders.set(gate)
            val output = ByteArrayOutputStream()
            val old = worker.submit<Boolean> { reader.serve("GET", mapOf("range" to "bytes=0-3"), output) }
            assertTrue(gate.started.await(5, TimeUnit.SECONDS))
            reader.prepareSeek()
            gate.release.countDown()
            assertTrue(old.get(5, TimeUnit.SECONDS))
            assertEquals("The old probe must not start a media response after seek", 0, output.size())
            assertTrue(reader.timelineSnapshot().bytes.isEmpty())
            assertEquals(0L, cache.usedBytes.value)
        } } finally { gate.release.countDown(); worker.shutdownNow() }
    }

    @Test fun nativeSeekRejectsATimelineSampleQueuedBeforeTheSeek() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        reader(cache).use { reader ->
            reader.serve("GET", mapOf("range" to "bytes=0-3"), ByteArrayOutputStream())
            val stale = reader.timelineSnapshot()
            reader.nativeSeek()
            val ranges = listOf(CachedTimeRange(0, 2000))
            assertTrue(reader.timelineState(ranges, 160_000, stale)?.ranges.orEmpty().isEmpty())
            assertEquals(ranges, reader.timelineState(ranges, 160_000)?.ranges.orEmpty())
        }
    }
}
