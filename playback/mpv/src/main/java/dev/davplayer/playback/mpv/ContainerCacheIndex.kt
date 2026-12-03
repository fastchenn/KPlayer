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

/** Only snap a playing seek to a nearby, indexed video frame inside the same white bar. */
internal class CachedSeekPoints(private val times: LongArray, private val originMs: Long) {
    fun near(targetMs: Long, currentMs: Long, range: CachedTimeRange): Long? {
        if (kotlin.math.abs(targetMs - currentMs) < 2_000 || times.isEmpty()) return null
        val at = lastPositionAtOrBefore(times.size, targetMs.toDouble() + originMs) { times[it].toDouble() }
        return listOfNotNull(times.getOrNull(at), times.getOrNull(at + 1))
            .map { it - originMs }
            .filter { it in range.startMs until range.endMs && kotlin.math.abs(it - targetMs) <= 1_000 }
            .minByOrNull { kotlin.math.abs(it - targetMs) }
    }
}
