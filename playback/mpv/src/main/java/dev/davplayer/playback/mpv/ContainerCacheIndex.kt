package dev.davplayer.playback.mpv

import dev.davplayer.playback.api.CacheDownloadProgress
import dev.davplayer.playback.api.CachedTimeRange

/** A media-time map derived from container offsets, never from average bitrate. */
internal interface ContainerCacheIndex {
    val ready: Boolean
    fun playbackOffset(positionMs: Long, originMs: Long): Long?
    fun proofs(available: List<CachedByteRange>, durationMs: Long?, originMs: Long = 0): List<CachedTimeProof>
    fun metadataRanges(): List<CachedByteRange>
    fun videoKeyframesMs(): LongArray
}

/** Returns the last indexed timestamp at or before the playback position. */
internal inline fun lastPositionAtOrBefore(size: Int, timeMs: Double, timestamp: (Int) -> Double): Int {
    var low = 0
    var high = size
    while (low < high) {
        val mid = (low + high) ushr 1
        if (timestamp(mid) <= timeMs) low = mid + 1 else high = mid
    }
    return low - 1
}

internal data class CachedTimelineState(val ranges: List<CachedTimeRange>, val progress: CacheDownloadProgress)

internal fun coversBytes(available: List<CachedByteRange>, start: Long, end: Long): Boolean {
    var low = 0
    var high = available.size
    while (low < high) {
        val mid = (low + high) ushr 1
        if (available[mid].start <= start) low = mid + 1 else high = mid
    }
    return low > 0 && available[low - 1].end >= end
}

/** Avoid decoding the tail of a long GOP when the next cached video key is already close.
 * Seek precisely a few frames into the new GOP. A raw keyframe seek can land one whole
 * GOP early when the demuxer backs up for audio priming or reordered video packets.
 */
internal class CachedSeekPoints(private val times: LongArray, private val originMs: Long) {
    fun near(targetMs: Long, currentMs: Long, range: CachedTimeRange): Long? {
        if (kotlin.math.abs(targetMs - currentMs) < 2_000 || times.isEmpty()) return null
        val at = lastPositionAtOrBefore(times.size, targetMs.toDouble() + originMs) { times[it].toDouble() }
        val previous = times.getOrNull(at)?.minus(originMs) ?: return null
        if (targetMs - previous < 1_000) return null
        val next = times.getOrNull(at + 1)?.minus(originMs) ?: return null
        // Keep both the restart frame and the landing time within the proven disk range.
        if (next !in range.startMs until range.endMs || next - targetMs > 850) return null
        val landing = next + 150
        return landing.takeIf { it < range.endMs }
    }
}
