package dev.davplayer.playback.mpv

import java.io.File
import java.io.IOException
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class PlaybackDiskCacheTest {
    @get:Rule val temporary = TemporaryFolder()
    private val key = PlaybackDiskCache.key("video-id")

    @Test fun completedBlocksSurviveReopeningAndReportTheirActualSize() {
        val directory = temporary.newFolder()
        val cache = PlaybackDiskCache(directory, maxBytes = 100)
        cache.put(key, 0, byteArrayOf(1, 2, 3), cache.generation())
        assertEquals(3L, cache.usedBytes.value)
        val reopened = PlaybackDiskCache(directory, maxBytes = 100)
        reopened.refreshUsage()
        assertEquals(3L, reopened.usedBytes.value)
        assertArrayEquals(byteArrayOf(1, 2, 3), reopened.read(key, 0, 3))
    }

    @Test fun evictsTheLeastRecentlyReadBlockToStayWithinTheLimit() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 6)
        repeat(2) { cache.put(key, it.toLong(), ByteArray(3) { 1 }, cache.generation()) }
        assertNotNull(cache.read(key, 0, 3))
        cache.put(key, 2, ByteArray(3) { 2 }, cache.generation())
        assertEquals(6L, cache.usedBytes.value)
        assertNull(cache.read(key, 1, 3))
        assertNotNull(cache.read(key, 0, 3))
        assertNotNull(cache.read(key, 2, 3))
    }

    @Test fun aSeekCanReadAnOpenExtentEvenWhenTheCacheEvictsItsBlock() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 4)
        val data = byteArrayOf(1, 2, 3, 4)
        cache.put(key, 0, data, cache.generation())
        assertNull(cache.openSlice(key, 0, 2, 5, 6))
        cache.openSlice(key, 0, 2, 4, 4)!!.use { open ->
            cache.put(key, 1, data, cache.generation())
            assertNull(cache.openSlice(key, 0, 0, 4, 4))
            assertEquals(3, open.read())
            assertEquals(4, open.read())
        }
    }

    @Test fun cachedSeekReadDoesNotWaitForAnotherBlocksStorageFlush() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val existing = byteArrayOf(17, 33)
        cache.put(key, 0, existing, cache.generation())
        val started = CountDownLatch(1)
        val release = CountDownLatch(1)
        val workers = Executors.newFixedThreadPool(2)
        try {
            val writing = workers.submit<Boolean> {
                val data = ByteArray(PlaybackDiskCache.BLOCK_BYTES)
                cache.append(key, 1, 0, data, 0, data.size, cache.generation()) {
                    started.countDown()
                    check(release.await(5, TimeUnit.SECONDS))
                }
            }
            assertTrue(started.await(5, TimeUnit.SECONDS))
            val packet = workers.submit<Int> { cache.openSlice(key, 0L, 1, 2, existing.size)!!.use { it.read() } }
            assertEquals(33, packet.get(2, TimeUnit.SECONDS).toInt())
            release.countDown()
            assertTrue(writing.get(5, TimeUnit.SECONDS))
        } finally { release.countDown(); workers.shutdownNow() }
    }

    @Test fun failedFlushDoesNotDeleteAReplacementForTheSameBlock() {
        val cache = PlaybackDiskCache(temporary.newFolder())
        val data = ByteArray(PlaybackDiskCache.BLOCK_BYTES)
        assertFalse(cache.append(key, 0, 0, data, 0, data.size, cache.generation()) {
            cache.clear()
            cache.put(key, 0, byteArrayOf(17), cache.generation())
            throw IOException("Failed flush of old inode")
        })
        assertArrayEquals(byteArrayOf(17), cache.read(key, 0, 1))
    }

    @Test fun reducingTheLimitTrimsExistingDataImmediately() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 9)
        repeat(3) { cache.put(key, it.toLong(), ByteArray(3), cache.generation()) }
        cache.configure(true, 3)
        assertEquals(3L, cache.usedBytes.value)
        assertNull(cache.read(key, 0, 3))
        assertNotNull(cache.read(key, 2, 3))
    }

    @Test fun disablingBypassesReadsAndWritesButRetainsExistingData() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 10)
        cache.put(key, 0, ByteArray(3), cache.generation())
        cache.configure(false, 10)
        assertNull(cache.read(key, 0, 3))
        cache.put(key, 1, ByteArray(3), cache.generation())
        assertEquals(3L, cache.usedBytes.value)
        cache.configure(true, 10)
        assertNotNull(cache.read(key, 0, 3))
        assertNull(cache.read(key, 1, 3))
    }

    @Test fun clearingInvalidatesInflightWritesAndAllowsFutureDownloads() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 100)
        val generation = cache.generation()
        cache.put(key, 0, ByteArray(3), generation)
        cache.clear()
        cache.put(key, 1, ByteArray(3), generation)
        assertEquals(0L, cache.usedBytes.value)
        assertNull(cache.read(key, 0, 3))
        assertNull(cache.read(key, 1, 3))
        cache.put(key, 1, ByteArray(3), cache.generation())
        assertEquals(3L, cache.usedBytes.value)
    }

    @Test fun deletedAndTruncatedBlocksDoNotLeaveInflatedUsage() {
        val directory = temporary.newFolder()
        val cache = PlaybackDiskCache(directory, maxBytes = 100)
        cache.put(key, 0, ByteArray(3), cache.generation())
        directory.listFiles()!!.single().writeBytes(byteArrayOf(1))
        assertNull(cache.read(key, 0, 3))
        assertEquals(0L, cache.usedBytes.value)
        cache.put(key, 0, ByteArray(3), cache.generation())
        directory.listFiles()!!.single().delete()
        assertNull(cache.read(key, 0, 3))
        assertEquals(0L, cache.usedBytes.value)
    }

    @Test fun incompleteTemporaryFilesAreRemovedOnStartup() {
        val directory = temporary.newFolder()
        File(directory, "abandoned.part").writeBytes(ByteArray(10))
        val cache = PlaybackDiskCache(directory)
        cache.refreshUsage()
        assertEquals(0L, cache.usedBytes.value)
        assertTrue(directory.listFiles()!!.isEmpty())
    }

    @Test fun corruptOverflowingBlockNamesDoNotCrashStartupAndCanStillBeCleared() {
        val directory = temporary.newFolder()
        File(directory, "$key.999999999999999999999999999999999.blk").writeBytes(byteArrayOf(1))
        val cache = PlaybackDiskCache(directory)
        cache.refreshUsage()
        assertTrue(cache.byteRanges(key).isEmpty())
        cache.clear()
        assertTrue(directory.listFiles()!!.isEmpty())
    }

    @Test fun unwritableCacheDirectoryDoesNotThrowFromPlaybackWrites() {
        val directory = temporary.newFile()
        val cache = PlaybackDiskCache(directory)
        cache.put(key, 0, ByteArray(3), cache.generation())
        assertEquals(0L, cache.usedBytes.value)
        assertNull(cache.read(key, 0, 3))
        assertNotNull(cache.writeIssue.value)
    }

    @Test fun partialBlocksSurviveRestartAndCanBeContinuedWithoutHoles() {
        val directory = temporary.newFolder()
        var cache = PlaybackDiskCache(directory, maxBytes = 100)
        assertTrue(cache.append(key, 0, 0, byteArrayOf(1, 2, 3), 0, 3, cache.generation()))
        assertEquals(3L, cache.usedBytes.value)
        cache = PlaybackDiskCache(directory, maxBytes = 100)
        assertArrayEquals(byteArrayOf(1, 2, 3), cache.readPrefix(key, 0, 6))
        assertFalse(cache.append(key, 0, 4, byteArrayOf(9), 0, 1, cache.generation()))
        assertTrue(cache.append(key, 0, 2, byteArrayOf(3, 4, 5), 0, 3, cache.generation()))
        assertArrayEquals(byteArrayOf(1, 2, 3, 4, 5), cache.readPrefix(key, 0, 6))
        assertEquals(5L, cache.usedBytes.value)
    }

    @Test fun growingBlockEvictsOtherBlocksAndClearRejectsItsOldWriter() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 6)
        val generation = cache.generation()
        cache.append(key, 0, 0, ByteArray(3), 0, 3, generation)
        cache.append(key, 1, 0, ByteArray(3), 0, 3, generation)
        cache.append(key, 0, 3, byteArrayOf(4), 0, 1, generation)
        assertEquals(4L, cache.usedBytes.value)
        assertNull(cache.readPrefix(key, 1, 3))
        cache.clear()
        assertFalse(cache.append(key, 0, 0, byteArrayOf(1), 0, 1, generation))
        assertEquals(0L, cache.usedBytes.value)
    }

    @Test fun activeMetadataSurvivesPayloadEvictionAndIsReleasedOnClose() {
        val block = PlaybackDiskCache.BLOCK_BYTES
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = block * 4L)
        val owner = Any()
        cache.retainMetadata(owner, key, listOf(CachedByteRange(0, 16)))
        repeat(8) { cache.put(key, it.toLong(), ByteArray(block), cache.generation()) }
        assertNotNull(cache.readRange(key, 0, 16))
        assertNull(cache.readRange(key, block.toLong(), 16))
        assertTrue(cache.usedBytes.value <= block * 4L)
        cache.releaseMetadata(owner)
        repeat(4) { cache.put(key, (it + 8).toLong(), ByteArray(block), cache.generation()) }
        assertNull(cache.readRange(key, 0, 16))
    }

    @Test fun metadataProtectionIsBoundedAndCapacityChangesCanStillTrimEverything() {
        val block = PlaybackDiskCache.BLOCK_BYTES
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = block * 4L)
        cache.retainMetadata(Any(), key, listOf(CachedByteRange(0, block * 100L)))
        repeat(8) { cache.put(key, it.toLong(), ByteArray(block), cache.generation()) }
        assertTrue(cache.usedBytes.value <= block * 4L)
        assertNotNull(cache.readRange(key, 0, 1))
        assertNotNull(cache.readRange(key, block.toLong(), 1))
        assertNull(cache.readRange(key, block * 2L, 1))
        cache.configure(true, 0)
        assertEquals(0L, cache.usedBytes.value)
    }

    @Test fun nextCachedBlockLookupDoesNotTouchLruOrStatUnrelatedFiles() {
        val cache = PlaybackDiskCache(temporary.newFolder(), maxBytes = 9)
        cache.put(key, 2, ByteArray(3), cache.generation())
        cache.put(key, 10, ByteArray(3), cache.generation())
        assertEquals(PlaybackDiskCache.BLOCK_BYTES * 10L, cache.nextCachedStart(key, PlaybackDiskCache.BLOCK_BYTES * 2L))
        assertNull(cache.nextCachedStart(key, PlaybackDiskCache.BLOCK_BYTES * 10L))
        cache.put(key, 11, ByteArray(3), cache.generation())
        cache.put(key, 12, ByteArray(3), cache.generation())
        assertNull(cache.read(key, 2, 3))
    }

    @Test fun persistentIndexRequiresPayloadAndDoesNotContainServerCredentials() {
        val directory = temporary.newFolder()
        val cache = PlaybackDiskCache(directory)
        val namespace = PlaybackDiskCache.namespace("account-file")
        val info = CachedMediaInfo(key, 16, "version", "video/mp4", listOf(CachedSubtitle("/dav/电影.sc.srt", "电影.sc.srt")))
        cache.remember(namespace, info, cache.generation())
        assertNull(cache.cachedMedia("account-file"))
        cache.append(key, 0, 0, byteArrayOf(1, 2), 0, 2, cache.generation())
        assertEquals(info, PlaybackDiskCache(directory).cachedMedia("account-file"))
        cache.clear()
        assertNull(PlaybackDiskCache(directory).cachedMedia("account-file"))
        assertTrue(directory.listFiles()!!.isEmpty())
    }
}
