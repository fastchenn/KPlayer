package dev.davplayer.playback.mpv

import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Color
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.PixelCopy
import androidx.test.platform.app.InstrumentationRegistry
import dev.davplayer.playback.api.*
import `is`.xyz.mpv.MPVLib
import java.io.Closeable
import java.io.File
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import kotlin.concurrent.thread
import kotlin.math.abs
import org.json.JSONObject
import org.junit.Assert.*
import org.junit.Test

/** Real three-hour containers, native decoder, background disk cache and offline seeks. */
class CacheTimelineDeviceTest {
    @Test fun threeHourMp4CompletesWhilePausedAndSeeksOffline() = verify("mp4")
    @Test fun threeHourMatroskaCompletesWhilePausedAndSeeksOffline() = verify("mkv")

    @Test fun speedChangesKeepTheAudioFilterAndBufferedSeekAvoidsAByteSeek() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val content = instrumentation.context.assets.open("timeline-vbr.mp4").use { it.readBytes() }
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MpvTestActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MpvTestActivity
        val directory = File(instrumentation.targetContext.cacheDir, "speed-and-seek-${System.nanoTime()}")
        var engine: MpvPlayerEngine? = null
        fun onMain(action: () -> Unit) = instrumentation.runOnMainSync(action)
        fun await(message: String, condition: () -> Boolean) {
            val deadline = System.nanoTime() + 15_000_000_000L
            while (System.nanoTime() < deadline) {
                if (condition()) return
                Thread.sleep(40)
            }
            throw AssertionError("$message: ${engine?.state?.value}")
        }
        fun byteSeeks(): Int {
            var count = -1
            onMain {
                val json = MPVLib.getPropertyString("demuxer-cache-state") ?: return@onMain
                count = JSONObject(json).optInt("debug-byte-level-seeks", -1)
            }
            return count
        }
        try {
            await("Surface unavailable") { activity.video.holder.surface.isValid }
            MediaServer(content).use { origin ->
                onMain {
                    engine = MpvPlayerEngine(activity, PlaybackDiskCache(directory))
                    activity.bind(engine)
                    engine!!.open(PlaybackRequest("speed-and-seek", origin.url, "fixture.mp4",
                        preferHardware = false, sourceSizeBytes = content.size.toLong()))
                }
                val player = engine!!
                await("Audio/video did not start") {
                    player.state.value.phase == PlaybackPhase.PLAYING &&
                        player.state.value.tracks.any { it.type == TrackType.AUDIO && it.selected }
                }
                for (speed in listOf(2f, 1f, 2f, 1f)) {
                    val before = player.state.value.positionMs
                    onMain { player.setSpeed(speed) }
                    await("Playback stopped at speed $speed") {
                        player.state.value.speed == speed && player.state.value.phase == PlaybackPhase.PLAYING &&
                            player.state.value.positionMs > before + 250
                    }
                    onMain { assertTrue(MPVLib.getPropertyString("af").orEmpty().contains("scaletempo2")) }
                }
                onMain { player.pause() }
                await("Expected both seek positions in the same demuxer buffer") {
                    var inBuffer = false
                    onMain { inBuffer = parseSeekableRanges(MPVLib.getPropertyString("demuxer-cache-state")).any {
                        player.state.value.positionMs in it.startMs until it.endMs && 8_000L in it.startMs until it.endMs
                    } }
                    inBuffer
                }
                await("A paused player kept the continuous output enabled") {
                    var enabled = true
                    onMain { enabled = MPVLib.getPropertyBoolean("audio-stream-silence") != false }
                    !enabled
                }
                val before = byteSeeks()
                assertTrue(before >= 0)
                onMain { player.seekTo(8_000) }
                await("Buffered seek did not reach its target") { abs(player.state.value.positionMs - 8_000) <= 250 }
                assertEquals("Seeking inside mpv's buffer should reuse its packets", before, byteSeeks())
                onMain { player.play() }
                await("Playback did not resume following a paused seek") {
                    var progressingAudio = false
                    onMain { progressingAudio = (MPVLib.getPropertyDouble("audio-pts") ?: 0.0) > 8.3 }
                    player.state.value.phase == PlaybackPhase.PLAYING && player.state.value.positionMs > 8_300 && progressingAudio
                }
            }
        } finally { onMain { engine?.release(); activity.bind(null); activity.finish() } }
    }

    @androidx.test.filters.SdkSuppress(minSdkVersion = 29)
    @Test fun partialDiskCacheShowsTheNewPictureAfterForwardBackwardAndRepeatedSeeksOffline() = verifyTransitions(false)

    @androidx.test.filters.SdkSuppress(minSdkVersion = 29)
    @Test fun partialDiskCacheSeeksWithAndroidDecoderPreferred() = verifyTransitions(true)

    private fun verifyTransitions(preferHardware: Boolean) {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        val bytes = instrumentation.context.assets.open("seek-colours.mp4").use { it.readBytes() }
        val activity = instrumentation.startActivitySync(Intent(context, MpvTestActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MpvTestActivity
        val directory = File(context.cacheDir, "visible-seek-${System.nanoTime()}")
        val bitmap = Bitmap.createBitmap(16, 16, Bitmap.Config.ARGB_8888)
        val main = Handler(Looper.getMainLooper())
        var engine: MpvPlayerEngine? = null
        var local: NativeMpvClient? = null
        fun onMain(action: () -> Unit) = instrumentation.runOnMainSync(action)
        fun await(message: String, condition: () -> Boolean) {
            val deadline = SystemClock.elapsedRealtime() + 20_000
            while (!condition()) {
                check(SystemClock.elapsedRealtime() < deadline) { "$message: ${engine?.state?.value}" }
                Thread.sleep(15)
            }
        }
        fun visibleColour(): Int {
            val done = CountDownLatch(1)
            val status = AtomicInteger(-1)
            PixelCopy.request(activity.video, bitmap, { status.set(it); done.countDown() }, main)
            check(done.await(2, TimeUnit.SECONDS))
            if (status.get() != PixelCopy.SUCCESS) return Color.BLACK
            val pixel = bitmap.getPixel(8, 8)
            return Color.rgb(if (Color.red(pixel) > 140) 255 else 0,
                if (Color.green(pixel) > 140) 255 else 0, if (Color.blue(pixel) > 140) 255 else 0)
        }
        try {
            await("Surface unavailable") { activity.video.holder.surface.isValid }
            await("Test playback Activity did not get window focus") {
                var focused = false
                onMain { focused = activity.hasWindowFocus() }
                focused
            }
            SeekOutputCapture(instrumentation).use { capture ->
                MediaServer(bytes).use { origin ->
                    val cache = PlaybackDiskCache(directory)
                    val request = PlaybackRequest("visible-seek", origin.url, "seek-colours.mp4",
                        preferHardware = preferHardware, sourceSizeBytes = bytes.size.toLong(), precacheBytes = 8L * 1024 * 1024)
                    // Fix the extent before opening mpv. An unrestricted loopback origin can
                    // download a short fixture completely while probing, invalidating the comparison.
                    LoopbackMediaSource(request, diskCache = cache).use { source ->
                        val head = java.net.URL(source.url).openConnection() as java.net.HttpURLConnection
                        try { head.requestMethod = "HEAD"; assertEquals(200, head.responseCode) }
                        finally { head.disconnect() }
                    }
                    val key = cache.readMedia(PlaybackDiskCache.namespace(request))!!.key
                    val block = PlaybackDiskCache.BLOCK_BYTES
                    val tail = bytes.lastIndex / block
                    assertTrue(tail > 4)
                    for (n in listOf(0, 1, 2, 3, tail))
                        cache.put(key, n.toLong(), bytes.copyOfRange(n * block, minOf((n + 1) * block, bytes.size)), cache.generation())
                    val requests = origin.requests.get()
                    origin.close()
                    val player = MpvPlayerEngine(activity, cache)
                    engine = player
                    onMain {
                        activity.bind(player)
                        player.open(request)
                        check(player.state.value.phase == PlaybackPhase.PREPARING) { "Cannot open test player: ${player.state.value}" }
                        MPVLib.setPropertyString("demuxer-max-bytes", "262144")
                        MPVLib.setPropertyString("demuxer-max-back-bytes", "131072")
                    }
                    await("Expected a partial white bar containing the test targets") {
                        val state = player.state.value
                        state.cacheProgress?.reachedEnd == false && state.cachedRanges.any { it.startMs < 9_000 && it.endMs > 31_000 }
                    }
                    await("Opening yellow picture missing") { visibleColour() == Color.YELLOW }
                    var packetRanges = emptyList<CachedTimeRange>()
                    onMain { packetRanges = parseSeekableRanges(MPVLib.getPropertyString("demuxer-cache-state")) }
                    assertFalse("First seek must require the on-disk white bar", packetRanges.any { 19_450L in it.startMs until it.endMs })
                    await("Missing 220 Hz opening tone at Android output") { capture.hasTone(220) }
                    var decoder: String? = null
                    onMain { decoder = MPVLib.getPropertyString("hwdec-current") }
                    val referencePeak = capture.recentPeak()
                    val sampleStart = capture.frames()
                    val audioLatencies = mutableListOf<Long>()
                    val localAudio = mutableListOf<Long>()
                    val times = mutableListOf<Long>()
                    fun measure(target: Long, colour: Int, burst: Boolean = false, preciseReference: Boolean = false) {
                        val started = SystemClock.elapsedRealtime()
                        if (!preciseReference) assertTrue(player.state.value.cachedRanges.any { target in it.startMs until it.endMs })
                        onMain {
                            if (preciseReference) {
                                local!!.seek(target, reuseBuffer = true)
                            } else if (burst) {
                                player.seekTo(target - 20_000)
                                player.seekBy(10_000)
                                player.seekBy(10_000)
                            } else player.seekTo(target)
                        }
                        await("New picture missing after seek to $target") { visibleColour() == colour }
                        times.add(SystemClock.elapsedRealtime() - started)
                        val hz = when (colour) { Color.GREEN -> 660; Color.RED -> 440; else -> 880 }
                        await("Missing $hz Hz target audio after seek to $target") { capture.hasTone(hz) }
                        (if (preciseReference) localAudio else audioLatencies).add(SystemClock.elapsedRealtime() - started)
                        if (!preciseReference) await("Position did not settle near $target") { abs(player.state.value.positionMs - target) <= 1_500 }
                    }
                    measure(19_450, Color.GREEN)
                    measure(9_450, Color.RED)
                    measure(29_450, Color.BLUE)
                    measure(19_450, Color.GREEN)
                    measure(9_450, Color.RED)
                    measure(29_450, Color.BLUE, burst = true)
                    // These fall in the middle of a long GOP, outside the nearby-keyframe shortcut.
                    measure(22_250, Color.GREEN)
                    measure(12_250, Color.RED)
                    measure(32_250, Color.BLUE)
                    val audio = capture.transitionsSince(sampleStart, referencePeak)
                    val optimized = times.toList()
                    times.clear()
                    // Measure the same pictures through a real local file on the same
                    // codec, GPU, audio device and Surface, with no loopback or disk cache.
                    val file = File(directory, "reference.mp4").apply { writeBytes(bytes) }
                    onMain {
                        player.release()
                        activity.bind(null)
                        local = NativeMpvClient(activity, { _, _ -> }, {}).also {
                            it.initialize(hardware = preferHardware, paused = false, speed = 1f, cacheEnabled = false)
                            it.attach(activity.video.holder.surface)
                            it.size(activity.video.width, activity.video.height)
                            it.load(file.absolutePath, 0)
                        }
                    }
                    await("Local playback did not start") { visibleColour() == Color.YELLOW && capture.hasTone(220) }
                    val localStart = capture.frames()
                    val localPeak = capture.recentPeak()
                    for ((target, colour) in listOf(19_450L to Color.GREEN, 9_450L to Color.RED, 29_450L to Color.BLUE,
                        19_450L to Color.GREEN, 9_450L to Color.RED, 29_450L to Color.BLUE,
                        22_250L to Color.GREEN, 12_250L to Color.RED, 32_250L to Color.BLUE))
                        measure(target, colour, preciseReference = true)
                    val localTransition = capture.transitionsSince(localStart, localPeak)
                    val timings = "cached seek ms ($decoder): video=$optimized local-file-exact=$times audio=$audioLatencies local-file-audio=$localAudio " +
                        "longest quiet interval=${audio.first} ms (local ${localTransition.first} ms) " +
                        "peak sample step=${audio.second} x reference peak (local ${localTransition.second})"
                    android.util.Log.i("KPlayerSeekTest", timings)
                    instrumentation.sendStatus(0, android.os.Bundle().apply { putString("stream", timings + "\n") })
                    assertTrue(timings, optimized.takeLast(3).sorted()[1] <= times.takeLast(3).sorted()[1] + 100)
                    assertTrue(timings, optimized.max() < 500 && audioLatencies.max() < 750)
                    // A long-GOP MediaCodec seek also takes time on the actual local file.
                    // Bound its excess silence against that same decoder and source; keep
                    // the absolute deadline for software decoding as a separate guard.
                    assertTrue(timings, audio.first <= localTransition.first + 30 && audio.first < 300)
                    if (decoder == null || decoder == "no") assertTrue(timings, audio.first < 130)
                    assertTrue(timings, audio.second < 0.9)
                    assertEquals(requests, origin.requests.get())
                }
            }
        } finally {
            onMain { local?.close(); engine?.release(); activity.bind(null); activity.finish() }
            bitmap.recycle()
            directory.deleteRecursively()
        }
    }

    private fun verify(extension: String) {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val content = instrumentation.context.assets.open("timeline-3h.$extension").use { it.readBytes() }
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MpvTestActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MpvTestActivity
        val directory = File(instrumentation.targetContext.cacheDir, "long-cache-$extension-${System.nanoTime()}")
        var engine: MpvPlayerEngine? = null
        fun onMain(action: () -> Unit) = instrumentation.runOnMainSync(action)
        fun await(message: String, condition: () -> Boolean) {
            val deadline = System.nanoTime() + 30_000_000_000L
            while (System.nanoTime() < deadline) { if (condition()) return; Thread.sleep(50) }
            throw AssertionError("$message: ${engine?.state?.value}")
        }
        try {
            await("Surface unavailable") { activity.video.holder.surface.isValid }
            MediaServer(content).use { origin ->
                val request = PlaybackRequest("long-device-$extension", origin.url, "three-hours.$extension", preferHardware = false,
                    cacheIdentity = "long-device-$extension", sourceSizeBytes = content.size.toLong())
                onMain {
                    engine = MpvPlayerEngine(activity, PlaybackDiskCache(directory, maxBytes = 64L * 1024 * 1024))
                    activity.bind(engine)
                    engine!!.open(request)
                }
                await("Native decoder did not report three-hour duration") {
                    (engine!!.state.value.durationMs?.let { it in 10_799_000L..10_801_000L } == true) && engine!!.state.value.positionKnown
                }
                onMain { engine!!.pause() }
                await("Paused background download did not publish full disk coverage") {
                    val state = engine!!.state.value
                    state.cacheProgress?.reachedEnd == true && state.cachedRanges == listOf(CachedTimeRange(0, state.durationMs!!))
                }
                val requests = origin.requests.get()
                origin.close()
                onMain { engine!!.seekTo(7_200_000) }
                await("Offline two-hour seek failed") { engine!!.state.value.positionMs >= 7_199_000 && engine!!.state.value.phase != PlaybackPhase.ERROR }
                assertEquals(requests, origin.requests.get())
                assertEquals(listOf(CachedTimeRange(0, engine!!.state.value.durationMs!!)), engine!!.state.value.cachedRanges)
                onMain { engine!!.release(); activity.bind(null) }
                onMain {
                    engine = MpvPlayerEngine(activity, PlaybackDiskCache(directory, maxBytes = 64L * 1024 * 1024))
                    activity.bind(engine)
                    engine!!.open(PlaybackRequest(request.mediaId, request.url, request.title, startPositionMs = 7_200_000,
                        preferHardware = false, cacheIdentity = request.cacheIdentity, sourceSizeBytes = content.size.toLong()))
                }
                await("Offline reopening lost playback or white bar") {
                    val state = engine!!.state.value
                    state.positionMs >= 7_199_000 && state.cacheProgress?.reachedEnd == true &&
                        state.cachedRanges == listOf(CachedTimeRange(0, state.durationMs ?: 1))
                }
                assertEquals(requests, origin.requests.get())
            }
        } finally { onMain { engine?.release(); activity.bind(null); activity.finish() } }
    }

    private class MediaServer(private val bytes: ByteArray) : Closeable {
        private val socket = ServerSocket(0, 16, InetAddress.getByName("127.0.0.1"))
        private val clients = ConcurrentHashMap.newKeySet<Socket>()
        private val workers = Executors.newFixedThreadPool(8)
        val requests = AtomicInteger()
        val url = "http://127.0.0.1:${socket.localPort}/video"
        private val listener = thread(isDaemon = true, name = "long-video-fixture") {
            while (!socket.isClosed) {
                val client = try { socket.accept() } catch (_: Exception) { break }
                clients.add(client)
                workers.execute {
                    try { client.use { connection ->
                        connection.soTimeout = 5_000
                        val input = connection.getInputStream().bufferedReader()
                        val method = input.readLine().orEmpty().substringBefore(' ')
                        val headers = mutableMapOf<String, String>()
                        while (true) {
                            val line = input.readLine().orEmpty()
                            if (line.isEmpty()) break
                            headers[line.substringBefore(':').lowercase()] = line.substringAfter(':').trim()
                        }
                        requests.incrementAndGet()
                        val range = headers["range"]?.let { Regex("bytes=([0-9]+)-([0-9]*)").matchEntire(it) }
                        val start = range?.groupValues?.get(1)?.toInt() ?: 0
                        val end = range?.groupValues?.get(2)?.toIntOrNull()?.coerceAtMost(bytes.lastIndex) ?: bytes.lastIndex
                        val partial = range != null
                        val response = buildString {
                            append("HTTP/1.1 ${if (partial) "206 Partial Content" else "200 OK"}\r\n")
                            append("Content-Length: ${end - start + 1}\r\nAccept-Ranges: bytes\r\nConnection: close\r\n")
                            if (partial) append("Content-Range: bytes $start-$end/${bytes.size}\r\n")
                            append("\r\n")
                        }
                        connection.getOutputStream().apply {
                            write(response.toByteArray(Charsets.US_ASCII))
                            if (method != "HEAD") write(bytes, start, end - start + 1)
                            flush()
                        }
                    } } catch (_: java.io.IOException) { /* A seek cancels its previous request. */ }
                    finally { clients.remove(client) }
                }
            }
        }
        override fun close() {
            socket.close()
            clients.forEach { runCatching { it.close() } }
            workers.shutdownNow()
            listener.join(2_000)
        }
    }
}
