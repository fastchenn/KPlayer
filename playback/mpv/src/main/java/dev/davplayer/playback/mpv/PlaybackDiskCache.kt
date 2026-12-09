package dev.davplayer.playback.mpv

import java.io.File
import java.io.IOException
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.FileDescriptor
import java.io.FileOutputStream
import java.io.RandomAccessFile
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.MessageDigest
import java.util.TreeSet
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import dev.davplayer.playback.api.PlaybackRequest
import dev.davplayer.playback.api.CachedTimeRange
import dev.davplayer.playback.api.CacheDownloadProgress
import okhttp3.HttpUrl.Companion.toHttpUrl

data class CachedSubtitle(val encodedPath: String, val title: String, val sizeBytes: Long? = null, val modifiedAt: String? = null)
data class CachedMediaInfo(val key: String, val size: Long, val version: String?, val type: String?, val subtitles: List<CachedSubtitle>)

/** A private, bounded LRU of complete video blocks. All file operations run on IO workers. */
class PlaybackDiskCache(
    private val directory: File,
    enabled: Boolean = true,
    maxBytes: Long = 5L * 1024 * 1024 * 1024,
) {
    private val lock = Any()
    private data class Entry(val file: File, val size: Long)
    private val entries = LinkedHashMap<String, Entry>(16, .75f, true)
    private val blocks = mutableMapOf<String, TreeSet<Long>>()
    private val metadataPins = mutableMapOf<Any, Pair<String, Set<Long>>>()
    private val timelines = mutableMapOf<String, CachedTimeline>()
    private val usage = MutableStateFlow(0L)
    val usedBytes = usage.asStateFlow()
    private val issue = MutableStateFlow<String?>(null)
    val writeIssue = issue.asStateFlow()
    internal fun reportIssue(message: String) { issue.value = message }
    @Volatile var enabled = enabled
        private set
    private var maxBytes = maxBytes.coerceAtLeast(0)
    private var initialized = false
    private var epoch = 0L

    fun configure(enabled: Boolean, maxBytes: Long) = synchronized(lock) {
        initialize()
        if (this.enabled != enabled || this.maxBytes != maxBytes) epoch++
        this.enabled = enabled
        this.maxBytes = maxBytes.coerceAtLeast(0)
        metadataPins.clear()
        trimTo(this.maxBytes)
    }

    fun refreshUsage() = synchronized(lock) {
        initialized = false
        initialize()
    }

    fun clear() = synchronized(lock) {
        initialize()
        epoch++ // An in-flight download cannot put deleted data back after confirmation.
        var failed = false
        entries.values.toList().forEach { if (it.file.exists() && !it.file.delete()) failed = true }
        directory.listFiles().orEmpty().filter { it.name.endsWith(".media") || it.name.endsWith(".ranges") || it.name.endsWith(".blk") || it.name.endsWith(".part") }.forEach { if (!it.delete()) failed = true }
        timelines.clear()
        metadataPins.clear()
        mediaSizes.clear()
        initialized = false
        initialize()
        if (failed) throw IOException("Some cache files could not be removed")
        issue.value = null
    }

    internal fun directory(): File = directory

    internal fun generation(): Long = synchronized(lock) { epoch }

    internal fun readAheadBudget(): Long = synchronized(lock) {
        // Leave room for the playing block, metadata probes and a partially written block.
        (maxBytes - pinnedNames().size.toLong() * BLOCK_BYTES - 4L * BLOCK_BYTES).coerceAtLeast(BLOCK_BYTES.toLong())
    }

    /** Indexed lookup: read-ahead must not stat every block of a multi-GB file per block. */
    internal fun nextCachedStart(key: String, position: Long): Long? = synchronized(lock) {
        initialize()
        blocks[key]?.higher(position / BLOCK_BYTES)?.let { it * BLOCK_BYTES }
    }

    /** Inspect only this media's indexed blocks without touching LRU recency. */
    internal fun byteRanges(key: String): List<CachedByteRange> = synchronized(lock) {
        initialize()
        mergeByteRanges(blocks[key].orEmpty().mapNotNull { block ->
            val size = File(directory, "$key.$block.blk").length()
            if (size !in 1..BLOCK_BYTES.toLong()) return@mapNotNull null
            val start = block * BLOCK_BYTES
            CachedByteRange(start, start + size)
        })
    }

    /** Publish ranges and completion from ONE locked disk snapshot. */
    internal fun timelineState(key: String, observed: List<CachedTimeRange>, dependencies: List<CachedByteRange>, generation: Long,
        indexed: List<CachedTimeProof>, durationMs: Long?): CachedTimelineState = synchronized(lock) {
        if (!enabled || !key.matches(Regex("[a-f0-9]{64}"))) return CachedTimelineState(emptyList(), CacheDownloadProgress(0, false))
        initialize()
        val available = byteRanges(key)
        val mediaSize = readMediaSize(key)
        val complete = mediaSize != null && coversBytes(available, 0, mediaSize)
        val fullTime = durationMs?.takeIf { it > 0 && complete && generation == epoch }?.let { CachedTimeRange(0, it) }
        val ranges = timelines.getOrPut(key) { CachedTimeline(File(directory, "$key.ranges")) }
            .update(if (generation == epoch) observed else emptyList(),
                if (generation == epoch) dependencies else emptyList(), available,
                if (fullTime != null) listOf(CachedTimeProof(fullTime, listOf(CachedByteRange(0, mediaSize!!))))
                else if (generation == epoch) indexed else emptyList())
        CachedTimelineState(ranges, CacheDownloadProgress(available.sumOf { it.end - it.start }, complete))
    }

    private val mediaSizes = mutableMapOf<String, Long>()
    private fun readMediaSize(key: String): Long? = mediaSizes[key]

    /** Only actual bytes count as a cache hit. A metadata-only entry is insufficient. */
    fun cachedMedia(identity: String): CachedMediaInfo? = synchronized(lock) {
        if (!enabled) return null
        initialize()
        readMedia(namespace(identity))?.takeIf { media -> entries.any { (name, entry) ->
            name.startsWith("${media.key}.") && entry.file.length() > 0
        } }
    }

    fun cachedBytes(identity: String): Long = synchronized(lock) {
        val media = readMedia(namespace(identity)) ?: return 0
        directory.listFiles().orEmpty().filter { it.name.startsWith("${media.key}.") && it.name.endsWith(".blk") }.sumOf { it.length() }
    }

    internal fun readMedia(namespace: String): CachedMediaInfo? = synchronized(lock) {
        val file = File(directory, "$namespace.media")
        if (!file.isFile || file.length() > 1_048_576) return null
        try {
            DataInputStream(file.inputStream().buffered()).use { input ->
                if (input.readInt() != 0x4b504332) return null
                val key = input.readUTF()
                val size = input.readLong()
                val version = input.readUTF().ifEmpty { null }
                val type = input.readUTF().ifEmpty { null }
                val count = input.readInt()
                if (!key.matches(Regex("[a-f0-9]{64}")) || size <= 0 || count !in 0..64) return null
                val subtitles = List(count) { CachedSubtitle(input.readUTF(), input.readUTF(), input.readLong().takeIf { it > 0 }, input.readUTF().ifEmpty { null }) }
                if (subtitles.any { !it.encodedPath.startsWith('/') || it.encodedPath.length > 8192 || it.title.length > 2048 }) return null
                mediaSizes[key] = size
                CachedMediaInfo(key, size, version, type, subtitles)
            }
        } catch (_: IOException) { null }
    }

    internal fun remember(namespace: String, media: CachedMediaInfo, generation: Long): Unit = synchronized(lock) {
        if (!enabled || epoch != generation) return
        mediaSizes[media.key] = media.size
        var temporary: File? = null
        try {
            initialize()
            if (!directory.exists() && !directory.mkdirs()) throw IOException("Cannot create cache directory")
            temporary = File.createTempFile("media-", ".part", directory)
            DataOutputStream(temporary.outputStream().buffered()).use { output ->
                output.writeInt(0x4b504332); output.writeUTF(media.key); output.writeLong(media.size)
                output.writeUTF(media.version.orEmpty().take(4096)); output.writeUTF(media.type.orEmpty().take(256))
                output.writeInt(media.subtitles.size)
                media.subtitles.forEach { output.writeUTF(it.encodedPath); output.writeUTF(it.title); output.writeLong(it.sizeBytes ?: -1); output.writeUTF(it.modifiedAt.orEmpty().take(4096)) }
            }
            val destination = File(directory, "$namespace.media")
            Files.move(temporary.toPath(), destination.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
        } catch (_: IOException) { issue.value = "无法写入播放缓存，请检查设备剩余存储空间" }
        finally { temporary?.delete() }
    }

    /** Bounded, session-scoped protection; released on close, clear, or capacity changes. */
    internal fun retainMetadata(owner: Any, key: String, ranges: List<CachedByteRange>) = synchronized(lock) {
        if (!enabled) return
        val budget = minOf(64L * 1024 * 1024, maxBytes - BLOCK_BYTES, maxOf(maxBytes / 2, 2L * BLOCK_BYTES)).coerceAtLeast(0) / BLOCK_BYTES
        val selected = linkedSetOf<Long>()
        for (range in ranges) {
            val first = range.start / BLOCK_BYTES
            val last = (range.end - 1) / BLOCK_BYTES
            for (block in first..last) {
                if (selected.size >= budget) break
                selected.add(block)
            }
            if (selected.size >= budget) break
        }
        metadataPins[owner] = key to selected
    }

    internal fun releaseMetadata(owner: Any) = synchronized(lock) { metadataPins.remove(owner); Unit }

    private fun pinnedNames(): Set<String> = metadataPins.values.flatMap { (key, blocks) -> blocks.map { blockName(key, it) } }.toSet()

    /** Metadata inspection never fetches missing bytes or changes LRU recency. */
    internal fun readRange(key: String, position: Long, count: Int): ByteArray? = synchronized(lock) {
        if (!enabled || position < 0 || count !in 1..16_777_216 || position > Long.MAX_VALUE - count) return null
        initialize()
        val end = position + count
        for (block in position / BLOCK_BYTES..(end - 1) / BLOCK_BYTES) {
            val required = minOf(BLOCK_BYTES.toLong(), end - block * BLOCK_BYTES)
            if (File(directory, blockName(key, block)).length() < required) return null
        }
        val result = ByteArray(count)
        var written = 0
        try {
            while (written < count) {
                val offset = position + written
                val name = blockName(key, offset / BLOCK_BYTES)
                val file = File(directory, name)
                if (!file.isFile) return null
                val inBlock = (offset % BLOCK_BYTES).toInt()
                val amount = minOf(count - written, BLOCK_BYTES - inBlock)
                if (file.length() < inBlock + amount) return null
                RandomAccessFile(file, "r").use { input -> input.seek(inBlock.toLong()); input.readFully(result, written, amount) }
                written += amount
            }
            result
        } catch (_: IOException) { null }
    }

    internal fun prefixLength(key: String, block: Long, expectedBytes: Int): Int = synchronized(lock) {
        if (!enabled) return 0
        initialize()
        val name = blockName(key, block)
        val length = entries[name]?.file?.length() ?: return 0
        if (length !in 1..expectedBytes.toLong()) { remove(name); return 0 }
        length.toInt()
    }

    /** A block may contain a durable prefix; it is useful even before the whole block arrives. */
    internal fun readPrefix(key: String, block: Long, expectedBytes: Int): ByteArray? = synchronized(lock) {
        if (!enabled) return null
        initialize()
        val name = blockName(key, block)
        val file = entries[name]?.file ?: return null
        try {
            if (file.length() !in 1..expectedBytes.toLong()) { remove(name); return null }
            file.setLastModified(System.currentTimeMillis())
            file.readBytes()
        } catch (_: IOException) { remove(name); null }
    }

    /** Open a verified extent under the LRU lock. Its descriptor survives concurrent eviction. */
    internal fun openSlice(key: String, block: Long, from: Int, to: Int, expectedBytes: Int): RandomAccessFile? = synchronized(lock) {
        if (!enabled || from < 0 || from >= to || to > expectedBytes) return null
        initialize()
        val file = entries[blockName(key, block)]?.file ?: return null
        if (file.length() !in to.toLong()..expectedBytes.toLong()) return null
        val input = try { RandomAccessFile(file, "r") } catch (_: IOException) { return null }
        try {
            input.seek(from.toLong())
            file.setLastModified(System.currentTimeMillis())
            input
        } catch (_: IOException) { input.close(); null }
    }

    /** Append only contiguous bytes. No sparse holes may ever be returned as cached data. */
    internal fun append(key: String, block: Long, position: Int, data: ByteArray, offset: Int, count: Int,
        generation: Long, syncCompletedBlock: (FileDescriptor) -> Unit = FileDescriptor::sync): Boolean {
        val name = blockName(key, block)
        val file = File(directory, name)
        var output: FileOutputStream? = null
        var completed: Entry? = null
        try {
            synchronized(lock) {
                if (!enabled || epoch != generation || count <= 0) return false
                initialize()
                if (!directory.exists() && !directory.mkdirs()) throw IOException("Cannot create cache directory")
                val old = entries[name]?.size ?: 0
                val length = file.takeIf { it.isFile }?.length() ?: 0
                if (position > length || position.toLong() + count > BLOCK_BYTES) return false
                val overlap = (length - position).coerceIn(0, count.toLong()).toInt()
                val additional = count - overlap
                if (length + additional > maxBytes) { issue.value = "缓存容量不足，部分数据未保存"; return false }
                // Protect this growing block while evicting older blocks.
                val protected = entries.remove(name)
                usage.value = (usage.value - old).coerceAtLeast(0)
                trimTo((maxBytes - length - additional).coerceAtLeast(0))
                if (protected != null) entries[name] = protected
                usage.value += old
                if (usage.value - old + length + additional > maxBytes || directory.usableSpace < additional + 32L * 1024 * 1024)
                    throw IOException("Insufficient cache space")
                if (additional > 0) {
                    val stream = FileOutputStream(file, true)
                    output = stream
                    stream.write(data, offset + overlap, additional)
                }
                val entry = Entry(file, file.length())
                recordBlock(name, entry)
                usage.value = (usage.value - old + entry.size).coerceAtLeast(0)
                if (additional > 0 && entry.size == BLOCK_BYTES.toLong()) completed = entry
                issue.value = null
            }
            // The open descriptor identifies this inode even if the LRU evicts it.
            // Flushing a completed download must never serialize reads of other blocks.
            output?.use { stream ->
                output = null
                if (completed != null) syncCompletedBlock(stream.fd)
            }
            return true
        } catch (_: IOException) {
            synchronized(lock) {
                if (completed != null && entries[name] === completed) remove(name)
                issue.value = "无法写入播放缓存，请检查设备剩余存储空间"
            }
            return false
        } finally {
            // A failed write exits before the normal use/close path.
            try { output?.close() } catch (_: IOException) {}
        }
    }

    internal fun read(key: String, block: Long, expectedBytes: Int): ByteArray? = synchronized(lock) {
        if (!enabled) return null
        initialize()
        val name = blockName(key, block)
        val file = entries[name]?.file ?: return null
        try {
            if (file.length() != expectedBytes.toLong()) {
                remove(name)
                return null
            }
            val data = file.readBytes()
            if (data.size != expectedBytes) { remove(name); return null }
            file.setLastModified(System.currentTimeMillis())
            data
        } catch (_: IOException) { remove(name); null }
    }

    internal fun put(key: String, block: Long, data: ByteArray, generation: Long) = synchronized(lock) {
        if (!enabled || epoch != generation || data.isEmpty() || data.size > maxBytes) return
        initialize()
        val name = blockName(key, block)
        val destination = File(directory, name)
        var temporary: File? = null
        try {
            if (!directory.exists() && !directory.mkdirs()) throw IOException("Cannot create cache directory")
            remove(name)
            if (entries.containsKey(name)) return
            trimTo((maxBytes - data.size).coerceAtLeast(0))
            if (usage.value > maxBytes - data.size) return
            // Do not consume the last free space needed by Android and the rest of the app.
            if (directory.usableSpace < data.size + 32L * 1024 * 1024) throw IOException("Insufficient cache space")
            temporary = File.createTempFile("block-", ".part", directory)
            temporary.writeBytes(data)
            Files.move(temporary.toPath(), destination.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
            recordBlock(name, Entry(destination, destination.length()))
            usage.value += destination.length()
            issue.value = null
        } catch (_: IOException) {
            issue.value = "无法写入播放缓存，请检查设备剩余存储空间"
        } finally { temporary?.delete() }
    }

    private fun initialize() {
        if (initialized) return
        entries.clear()
        blocks.clear()
        val files = directory.listFiles().orEmpty()
        files.filter { it.isFile && it.name.endsWith(".part") }.forEach { it.delete() }
        files.filter { it.isFile && it.name.matches(Regex("[a-f0-9]{64}\\.[0-9]+\\.blk")) }
            .sortedBy(File::lastModified).forEach { recordBlock(it.name, Entry(it, it.length())) }
        val payloadKeys = entries.keys.map { it.substringBefore('.') }.toSet()
        files.filter { it.name.endsWith(".ranges") && it.name.removeSuffix(".ranges") !in payloadKeys }.forEach { it.delete() }
        usage.value = entries.values.sumOf { it.size }
        initialized = true
        trimTo(maxBytes)
    }

    private fun trimTo(limit: Long) {
        if (usage.value <= limit) return
        val pinned = pinnedNames()
        for (name in entries.keys.toList()) {
            if (usage.value <= limit) break
            if (name !in pinned) remove(name)
        }
    }

    private fun remove(name: String) {
        val entry = entries[name] ?: return
        val file = entry.file
        if (!file.exists() || file.delete()) {
            entries.remove(name)
            usage.value = (usage.value - entry.size).coerceAtLeast(0)
            val key = name.substringBefore('.')
            blocks[key]?.remove(name.substringAfter('.').removeSuffix(".blk").toLong())
            val timelineFile = File(directory, "$key.ranges")
            if ((key in timelines || timelineFile.exists()) && blocks[key].isNullOrEmpty()) {
                timelines.remove(key)
                timelineFile.delete()
            }
        }
    }

    private fun recordBlock(name: String, entry: Entry) {
        val block = name.substringAfter('.').removeSuffix(".blk").toLongOrNull() ?: return
        if (block < 0 || block > (Long.MAX_VALUE - BLOCK_BYTES) / BLOCK_BYTES) return
        entries[name] = entry
        blocks.getOrPut(name.substringBefore('.')) { TreeSet() }.add(block)
    }

    private fun blockName(key: String, block: Long): String {
        require(key.matches(Regex("[a-f0-9]{64}")) && block >= 0)
        return "$key.$block.blk"
    }

    companion object {
        internal const val BLOCK_BYTES = 2 * 1024 * 1024
        internal fun namespace(identity: String) = key("media-v3\u0000$identity")
        internal fun namespace(request: PlaybackRequest): String = request.cacheIdentity?.let(::namespace) ?: namespace(
            request.mediaId + "\u0000" + request.url.toHttpUrl().newBuilder().query(null).fragment(null).build() + "\u0000" +
                request.headers.entries.sortedBy { it.key.lowercase() }.joinToString("\u0000") { "${it.key.lowercase()}:${it.value}" })
        internal fun key(value: String): String = MessageDigest.getInstance("SHA-256")
            .digest(value.toByteArray(Charsets.UTF_8)).joinToString("") { "%02x".format(it) }

    }
}
