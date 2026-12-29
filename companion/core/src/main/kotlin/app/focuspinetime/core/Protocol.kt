package app.focuspinetime.core

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.LocalDateTime
import java.util.UUID

data class WatchStatus(
    /** An unsigned 32-bit number, as the server writes it. */
    val planId: Long,
    val results: Int,
    val stars: Int,
    val streak: Int,
)

/** The running routine on the watch. */
data class Progress(
    /** Days since 1970, 0 = no routine runs. */
    val date: Int,
    val wake: Int,
    /** Bits of the steps and questions that are done. */
    val done: Long,
    /** The bit that the watch asks about, 0xFF = none. */
    val asking: Int,
    val charging: Boolean,
    /** Another routine than the morning. The tablet doesn't have it. */
    val extra: Boolean = false,
    val checklist: Boolean = false,
)

/**
 * The part of protocol/PROTOCOL.md that the bridge needs. Plans and results are only carried:
 * the server writes the one and reads the other.
 */
object Protocol {
    const val VERSION = 3

    val SERVICE: UUID = UUID.fromString("7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250")
    val COMMAND: UUID = UUID.fromString("7a1c0001-5f3e-4d2b-9c86-e0b4a1d7f250")
    val STATUS: UUID = UUID.fromString("7a1c0002-5f3e-4d2b-9c86-e0b4a1d7f250")
    val RESULTS: UUID = UUID.fromString("7a1c0003-5f3e-4d2b-9c86-e0b4a1d7f250")
    val PROGRESS: UUID = UUID.fromString("7a1c0004-5f3e-4d2b-9c86-e0b4a1d7f250")
    val TIME_SERVICE: UUID = UUID.fromString("00001805-0000-1000-8000-00805f9b34fb")
    val CURRENT_TIME: UUID = UUID.fromString("00002a2b-0000-1000-8000-00805f9b34fb")

    private const val STATUS_SIZE = 13
    private const val PROGRESS_SIZE = 10
    private const val COMMAND_HEADER = 3

    private fun buffer(size: Int) = ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN)
    private fun ByteBuffer.u8() = get().toInt() and 0xFF
    private fun ByteBuffer.u16() = short.toInt() and 0xFFFF

    /** Null if this isn't a status of [VERSION]. */
    fun decodeStatus(bytes: ByteArray): WatchStatus? {
        if (bytes.size < STATUS_SIZE || bytes[0].toInt() != VERSION) return null
        val b = ByteBuffer.wrap(bytes, 2, bytes.size - 2).order(ByteOrder.LITTLE_ENDIAN)
        return WatchStatus(b.int.toLong() and 0xFFFFFFFFL, results = b.u8(), stars = b.u16(), streak = b.u16())
    }

    /** Null if this isn't a progress of [VERSION]. */
    fun decodeProgress(bytes: ByteArray): Progress? {
        if (bytes.size < PROGRESS_SIZE) return null
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val (date, wake) = b.u16() to b.u16()
        val done = b.int.toLong() and 0xFFFFFFFFL
        val asking = b.u8()
        val flags = b.u8()
        return Progress(date, wake, done, asking, flags and 1 != 0, extra = flags shr 1 != 0, checklist = flags shr 1 == 2)
    }

    /** What was tapped elsewhere in the routine that [running] is about. */
    fun setDone(running: Progress, done: Long): ByteArray =
        buffer(9).put(5).putShort(running.date.toShort()).putShort(running.wake.toShort()).putInt(done.toInt()).array()

    /** The writes to [COMMAND] that hand over [plan], none longer than [maxWrite] bytes. */
    fun transfer(plan: ByteArray, maxWrite: Int): List<ByteArray> {
        val chunk = maxWrite - COMMAND_HEADER
        val begin = buffer(3).put(1).putShort(plan.size.toShort()).array()
        val data = plan.indices.step(chunk).map { offset ->
            buffer(COMMAND_HEADER).put(2).putShort(offset.toShort()).array() +
                plan.copyOfRange(offset, minOf(offset + chunk, plan.size))
        }
        return listOf(begin) + data + byteArrayOf(3)
    }

    fun setStars(stars: Int, endStreak: Boolean): ByteArray =
        buffer(4).put(4).putShort(stars.toShort()).put(if (endStreak) 1 else 0).array()

    /** The value of the standard Current Time characteristic. */
    fun currentTime(now: LocalDateTime): ByteArray = buffer(10)
        .putShort(now.year.toShort()).put(now.monthValue.toByte()).put(now.dayOfMonth.toByte())
        .put(now.hour.toByte()).put(now.minute.toByte()).put(now.second.toByte())
        .put(now.dayOfWeek.value.toByte()).put((now.nano / 1_000_000 * 256 / 1000).toByte()).put(0).array()
}
