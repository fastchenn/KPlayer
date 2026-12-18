package dev.davplayer.playback.mpv

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.view.Surface
import dev.davplayer.playback.api.MediaTrack
import dev.davplayer.playback.api.TrackType
import `is`.xyz.mpv.MPVLib

/** The pinned upstream JNI bridge owns one global mpv_handle per process. */
internal class NativeMpvClient(
    private val context: Context,
    private val onProperty: (String, Any?) -> Unit,
    private val onEvent: (Int) -> Unit,
) : MPVLib.EventObserver {
    private var created = false
    private var videoOutput = "gpu"
    private var preferredHwdec = "no"
    private var largeProfile5Video = false
    private var fastVideoFilter = false
    private val main = Handler(Looper.getMainLooper())
    private var continuousAudio = false
    private var continuousAudioSupported = false
    private val stopSilentOutput = Runnable { setContinuousAudio(false) }
    private var seekCacheDisabled = false
    private var diskSeekTiming = false
    private var focusVolume = 100.0
    private var seekGain = 1.0
    private var lastSpeed = 1f

    fun initialize(hardware: Boolean, paused: Boolean, speed: Float, cacheEnabled: Boolean = true) {
        check(owner == null) { "A libmpv session is already active" }
        owner = this
        try {
            MPVLib.create(context.applicationContext)
            created = true
            preferredHwdec = if (hardware) "mediacodec,mediacodec-copy" else "no"
            lastSpeed = speed
            continuousAudioSupported = cacheEnabled
            continuousAudio = cacheEnabled && !paused
            val options = mapOf(
                "msg-level" to "all=no", "config" to "no", "load-scripts" to "no",
                "ytdl" to "no", "access-references" to "no", "autoload-files" to "no",
                "profile" to "fast", "vo" to videoOutput, "gpu-context" to "android", "opengl-es" to "yes",
                // AAudio pulls small PCM buffers on the device clock. AudioTrack's
                // much larger blocking writes can overlap a seek's pause/flush.
                "ao" to "aaudio,audiotrack,opensles", "aaudio-performance-mode" to "low-latency",
                // Keep the AAudio callback on its existing clock across decoder seeks.
                // Its callback zero-fills missing PCM instead of stopping and flushing the device.
                "audio-stream-silence" to if (continuousAudio) "yes" else "no", "hwdec" to preferredHwdec,
                "idle" to "yes", "force-window" to "no", "keep-open" to "yes",
                "pause" to if (paused) "yes" else "no", "speed" to speed.toString(),
                // Keep pitch correction connected at 1× as well as during a temporary boost.
                "af" to "scaletempo2",
                "cache" to if (cacheEnabled) "yes" else "no", "demuxer-max-bytes" to "67108864", "demuxer-max-back-bytes" to "16777216",
                "network-timeout" to "30", "save-position-on-quit" to "no", "http-proxy" to "",
                "input-default-bindings" to "no", "osc" to "no", "osd-level" to "0",
            )
            options.forEach { (name, value) ->
                check(MPVLib.setOptionString(name, value) >= 0) { "Unsupported libmpv option: $name" }
            }
            MPVLib.addObserver(this)
            MPVLib.init()
            for (name in listOf("time-pos", "duration", "speed", "demuxer-cache-time", "demuxer-cache-duration")) {
                MPVLib.observeProperty(name, MPVLib.MpvFormat.MPV_FORMAT_DOUBLE)
            }
            for (name in listOf("pause", "paused-for-cache", "eof-reached", "seekable")) MPVLib.observeProperty(name, MPVLib.MpvFormat.MPV_FORMAT_FLAG)
            MPVLib.observeProperty("track-list", MPVLib.MpvFormat.MPV_FORMAT_NONE)
        } catch (error: Exception) {
            close()
            throw error
        }
    }

    fun attach(surface: Surface) {
        MPVLib.attachSurface(surface)
        MPVLib.setPropertyString("vo", videoOutput)
        MPVLib.setPropertyString("force-window", "yes")
    }

    fun detach() {
        MPVLib.setPropertyString("vo", "null")
        MPVLib.setPropertyString("force-window", "no")
        MPVLib.detachSurface()
    }

    fun updateVideoOutput(surfaceAttached: Boolean) {
        // Profile 5 has no conventional HDR base layer. Preserve the decoded RPU
        // metadata and let libplacebo reshape the pixels before display mapping.
        val profile5 = MPVLib.getPropertyInt("current-tracks/video/dolby-vision-profile") == 5
        val output = if (profile5) "gpu-next" else "gpu"
        if (output != videoOutput) {
            videoOutput = output
            if (preferredHwdec != "no") MPVLib.setPropertyString("hwdec", if (profile5) "no" else preferredHwdec)
            if (surfaceAttached) MPVLib.setPropertyString("vo", output)
        }
        largeProfile5Video = profile5 && listOf("w", "h").any { axis ->
            val size = MPVLib.getPropertyInt("current-tracks/video/demux-$axis")
                ?.takeIf { it > 0 } ?: MPVLib.getPropertyInt("video-dec-params/$axis")
            (size ?: 0) > 1920
        }
        updateFastVideoFilter()
    }

    private fun updateFastVideoFilter() {
        val enable = largeProfile5Video && lastSpeed > 1f
        if (enable == fastVideoFilter) return
        fastVideoFilter = enable
        // Keep the original 10-bit samples' colour representation and frame RPU.
        // Halving both axes of UHD cuts the texture upload to one quarter.
        if (enable) {
            MPVLib.command(arrayOf("vf", "add", "@dv-speed:lavfi=[scale=w=1920:h=1920:force_original_aspect_ratio=decrease:force_divisible_by=2:flags=fast_bilinear]"))
        } else {
            MPVLib.command(arrayOf("vf", "remove", "@dv-speed"))
        }
        // Only skip non-reference HEVC pictures when the decoder actually falls behind audio.
        MPVLib.setPropertyString("framedrop", if (enable) "decoder+vo" else "vo")
    }

    fun size(width: Int, height: Int) { MPVLib.setPropertyString("android-surface-size", "${width}x$height") }
    fun load(url: String, startMs: Long) {
        if (startMs > 0) MPVLib.setOptionString("start", (startMs / 1000.0).toString())
        MPVLib.command(arrayOf("loadfile", url, "replace"))
    }
    fun pause(paused: Boolean) { MPVLib.setPropertyBoolean("pause", paused) }
    fun pauseChanged(paused: Boolean) {
        main.removeCallbacks(stopSilentOutput)
        if (paused && continuousAudio) {
            // Do not leave a silent hardware stream running while paused or in the background.
            main.postDelayed(stopSilentOutput, 400)
        } else if (!paused && continuousAudioSupported && !continuousAudio) {
            setContinuousAudio(true)
        }
    }
    fun audioReconfigured() {
        // AudioTrack uses blocking writes rather than zero-filled device callbacks.
        // Keep its normal pause/flush behaviour if Android falls back to that driver.
        if (continuousAudioSupported && MPVLib.getPropertyString("current-ao") in setOf("audiotrack", "opensles")) {
            continuousAudioSupported = false
            main.removeCallbacks(stopSilentOutput)
            setContinuousAudio(false)
        }
    }
    private fun setContinuousAudio(enabled: Boolean) {
        if (!created || continuousAudio == enabled) return
        continuousAudio = enabled
        MPVLib.setPropertyBoolean("audio-stream-silence", enabled)
        // The option is sampled when an output is opened. Reopen on an actual
        // pause/resume mode change only. Seeking never reopens the device.
        MPVLib.command(arrayOf("ao-reload"))
    }
    fun canSeekInBuffer(targetMs: Long): Boolean =
        !seekCacheDisabled && parseSeekableRanges(seekableRangesJson()).any {
            targetMs in it.startMs until it.endMs
        }

    fun seek(positionMs: Long, reuseBuffer: Boolean = false, diskHit: Boolean = false) {
        if (!reuseBuffer && !seekCacheDisabled) {
            // The next HTTP byte request reanchors persistent read-ahead after an out-of-buffer seek.
            seekCacheDisabled = true
            MPVLib.setPropertyString("demuxer-seekable-cache", "no")
        }
        if (reuseBuffer && seekCacheDisabled) restorePacketCache()
        // A loopback disk hit can underrun briefly while the demuxer refills.
        // Resume after a few packets, then restore normal remote rebuffering.
        setDiskSeekTiming(diskHit)
        MPVLib.command(arrayOf("seek", (positionMs / 1000.0).toString(), "absolute+exact"))
    }
    fun playbackRestarted() {
        restorePacketCache()
        setDiskSeekTiming(false)
    }
    private fun setDiskSeekTiming(diskHit: Boolean) {
        if (diskHit == diskSeekTiming) return
        diskSeekTiming = diskHit
        MPVLib.setPropertyDouble("cache-pause-wait", if (diskHit) 0.08 else 1.0)
        // Schedule the first decoded frame immediately. In particular MediaCodec
        // needn't decode an extra lookahead frame or wait for Surface presentation
        // before starting the target audio. Normal frame timing resumes on restart.
        MPVLib.setPropertyBoolean("video-latency-hacks", diskHit)
    }
    private fun restorePacketCache() {
        if (seekCacheDisabled) {
            MPVLib.setPropertyString("demuxer-seekable-cache", "auto")
            seekCacheDisabled = false
        }
    }
    fun timelineSample(playing: Boolean, speed: Float): PlaybackTimelineSample {
        val seeking = MPVLib.getPropertyBoolean("seeking") == true
        // Paused/no-op seeks must not leave cache range reporting disabled indefinitely.
        if ((seekCacheDisabled || diskSeekTiming) && !seeking) playbackRestarted()
        val position = if (seeking) null else MPVLib.getPropertyDouble("time-pos")?.let(MpvPlaybackState::secondsToMillis)
        val origin = MPVLib.getPropertyDouble("demuxer-start-time")?.takeIf { it.isFinite() }?.let { (it * 1000).toLong() } ?: 0
        return PlaybackTimelineSample(position, playing && !seeking, speed, origin)
    }
    fun speed(speed: Float) {
        if (speed == lastSpeed) return
        MPVLib.setPropertyDouble("speed", speed.toDouble())
        lastSpeed = speed
        updateFastVideoFilter()
    }
    fun volume(percent: Double) {
        focusVolume = percent
        MPVLib.setPropertyDouble("volume", focusVolume * seekGain)
    }
    fun beginSeekFade(): Long {
        if (seekGain <= 0.5) return 0
        seekGain(minOf(seekGain, 0.8))
        return 12
    }
    fun seekGain(gain: Double) {
        seekGain = gain
        MPVLib.setPropertyDouble("volume", focusVolume * seekGain)
    }
    fun eof() = MPVLib.getPropertyBoolean("eof-reached") == true
    fun seekableRangesJson(): String? = if (created) MPVLib.getPropertyString("demuxer-cache-state") else null
    fun addSubtitle(url: String, title: String) {
        // The pinned JNI command bridge is synchronous. mpv's async prefix keeps
        // remote subtitle probing off the UI thread; track-list reports completion.
        MPVLib.command(arrayOf("async", "sub-add", url, "auto", "$title（外挂）"))
    }
    fun select(type: TrackType, id: String?) { MPVLib.setPropertyString(if (type == TrackType.AUDIO) "aid" else "sid", id ?: "no") }

    fun tracks(): List<MediaTrack> = buildList {
        val count = (MPVLib.getPropertyInt("track-list/count") ?: 0).coerceIn(0, 256)
        repeat(count) { index ->
            val base = "track-list/$index"
            val type = when (MPVLib.getPropertyString("$base/type")) {
                "audio" -> TrackType.AUDIO
                "sub" -> TrackType.SUBTITLE
                else -> return@repeat
            }
            val id = MPVLib.getPropertyInt("$base/id")?.toString() ?: return@repeat
            val language = MPVLib.getPropertyString("$base/lang")
            val title = MPVLib.getPropertyString("$base/title")
            add(MediaTrack(id, type, listOfNotNull(title, language).filter(String::isNotBlank).joinToString(" · ")
                .ifEmpty { "${if (type == TrackType.AUDIO) "音轨" else "字幕"} $id" }, language,
                MPVLib.getPropertyBoolean("$base/selected") == true,
                MPVLib.getPropertyBoolean("$base/external") == true))
        }
    }

    fun close() {
        main.removeCallbacksAndMessages(null)
        MPVLib.removeObserver(this)
        if (created) { MPVLib.destroy(); created = false }
        if (owner === this) owner = null
    }

    // Callbacks come from the native event thread. The owner posts them to main;
    // never destroy/join the native event thread from inside these callbacks.
    override fun eventProperty(property: String) = onProperty(property, null)
    override fun eventProperty(property: String, value: Long) = onProperty(property, value)
    override fun eventProperty(property: String, value: Boolean) = onProperty(property, value)
    override fun eventProperty(property: String, value: String) = onProperty(property, value)
    override fun eventProperty(property: String, value: Double) = onProperty(property, value)
    override fun event(eventId: Int) = onEvent(eventId)

    companion object { private var owner: NativeMpvClient? = null }
}
