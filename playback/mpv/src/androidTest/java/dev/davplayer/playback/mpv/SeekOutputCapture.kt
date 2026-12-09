package dev.davplayer.playback.mpv

import android.Manifest
import android.app.Instrumentation
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import java.io.Closeable
import kotlin.concurrent.thread
import kotlin.math.abs

/** Capture the emulator's playback mix, including the device output queue after a seek. */
internal class SeekOutputCapture(private val instrumentation: Instrumentation) : Closeable {
    private val rate = 48_000
    private val samples = ShortArray(rate * 60)
    private var written = 0
    @Volatile private var running = true
    private val record: AudioRecord
    private val worker: Thread

    init {
        val automation = instrumentation.uiAutomation
        automation.grantRuntimePermission(instrumentation.context.packageName, Manifest.permission.RECORD_AUDIO)
        automation.adoptShellPermissionIdentity(Manifest.permission.RECORD_AUDIO, "android.permission.CAPTURE_AUDIO_OUTPUT")
        try {
            record = AudioRecord.Builder().setAudioSource(MediaRecorder.AudioSource.REMOTE_SUBMIX)
                .setAudioFormat(AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                    .setSampleRate(rate).setChannelMask(AudioFormat.CHANNEL_IN_STEREO).build())
                .setBufferSizeInBytes(rate * 2 * Short.SIZE_BYTES / 4).build()
            record.startRecording()
        } catch (error: Exception) {
            automation.dropShellPermissionIdentity()
            throw error
        }
        worker = thread(isDaemon = true, name = "test-playback-mix") {
            val stereo = ShortArray(960)
            while (running) {
                val count = record.read(stereo, 0, stereo.size)
                if (count <= 0) break
                synchronized(this) {
                    for (i in 0 until count - 1 step 2) {
                        samples[written % samples.size] = stereo[i]
                        written++
                    }
                }
            }
        }
    }

    @Synchronized fun frames() = written
    @Synchronized fun recentPeak(): Int = (maxOf(0, written - rate / 20) until written)
        .maxOfOrNull { abs(samples[it % samples.size].toInt()) } ?: 0

    @Synchronized fun hasTone(hz: Int): Boolean {
        val count = rate / 20
        if (written < count || recentPeak() < 20) return false
        var crossings = 0
        for (i in written - count + 1 until written) {
            if (samples[(i - 1) % samples.size] <= 0 && samples[i % samples.size] > 0) crossings++
        }
        return abs(crossings * 20 - hz) <= 24
    }

    @Synchronized fun transitionsSince(first: Int, referencePeak: Int): Pair<Int, Double> {
        check(referencePeak > 0 && written - first in 1..samples.size)
        var quiet = 0
        var longest = 0
        var step = 0
        for (i in maxOf(first, 1) until written) {
            val value = samples[i % samples.size].toInt()
            quiet = if (abs(value) < referencePeak / 30) quiet + 1 else 0
            longest = maxOf(quiet, longest)
            step = maxOf(step, abs(value - samples[(i - 1) % samples.size]))
        }
        return longest * 1000 / rate to step.toDouble() / referencePeak
    }

    override fun close() {
        running = false
        try {
            record.stop()
            worker.join(2000)
        } finally {
            record.release()
            instrumentation.uiAutomation.dropShellPermissionIdentity()
        }
    }
}
