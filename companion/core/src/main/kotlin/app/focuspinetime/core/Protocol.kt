package app.focuspinetime.core

import kotlinx.serialization.Serializable
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.LocalDate
import java.time.LocalDateTime
import java.util.UUID
import java.util.zip.CRC32

/** How one routine went, as the watch reports it. */
@Serializable
data class Result(
    val date: String,
    val start: Int,
    val stepCount: Int,
    val doneSteps: Int,
    val star: Boolean,
    /** Minutes after midnight, null = not finished. */
    val finishedAt: Int?,
)

data class WatchStatus(val version: Int, val entries: Int, val planId: Int, val results: Int)

/** The bytes of protocol/PROTOCOL.md. */
object Protocol {
    const val VERSION = 1
    const val MAX_STEPS = 12
    const val MAX_STEP_MINUTES = 120
    const val MAX_REMINDERS = 5

    val SERVICE: UUID = UUID.fromString("7a1c0000-5f3e-4d2b-9c86-e0b4a1d7f250")
    val COMMAND: UUID = UUID.fromString("7a1c0001-5f3e-4d2b-9c86-e0b4a1d7f250")
    val STATUS: UUID = UUID.fromString("7a1c0002-5f3e-4d2b-9c86-e0b4a1d7f250")
    val RESULTS: UUID = UUID.fromString("7a1c0003-5f3e-4d2b-9c86-e0b4a1d7f250")
    val TIME_SERVICE: UUID = UUID.fromString("00001805-0000-1000-8000-00805f9b34fb")
    val CURRENT_TIME: UUID = UUID.fromString("00002a2b-0000-1000-8000-00805f9b34fb")

    private const val RESULT_SIZE = 10
    private const val COMMAND_HEADER = 3

    private fun buffer(size: Int) = ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN)
    private fun crc(bytes: ByteArray) = CRC32().apply { update(bytes) }.value.toInt()
    private fun ByteBuffer.u8() = get().toInt() and 0xFF
    private fun ByteBuffer.u16() = short.toInt() and 0xFFFF

    /** Same entries, same id: this is how the phone sees that the watch is up to date. */
    fun planId(entries: List<Entry>): Int = crc(encodeEntries(entries))

    fun encodePlan(entries: List<Entry>, planId: Int = planId(entries)): ByteArray {
        val body = encodeEntries(entries)
        val head = buffer(8 + body.size)
            .put('F'.code.toByte()).put('P'.code.toByte()).put(VERSION.toByte()).put(entries.size.toByte())
            .putInt(planId).put(body).array()
        return head + buffer(4).putInt(crc(head)).array()
    }

    private fun encodeEntries(entries: List<Entry>): ByteArray {
        val out = buffer(entries.sumOf { 6 + 4 * it.steps.size })
        for (e in entries) {
            out.putShort(e.date.toEpochDay().toShort()).putShort(e.start.toShort()).put(0).put(e.steps.size.toByte())
            for (s in e.steps) {
                out.put(Icons[s.icon].id.toByte()).put(s.color.toByte()).put(s.minutes.toByte()).put(s.reminders.toByte())
            }
        }
        return out.array()
    }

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

    fun decodeStatus(bytes: ByteArray): WatchStatus = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN).let {
        WatchStatus(it.u8(), it.u8(), it.int, it.u8())
    }

    fun decodeResults(bytes: ByteArray): List<Result> {
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        return List(bytes.size / RESULT_SIZE) {
            val date = LocalDate.ofEpochDay(b.u16().toLong()).toString()
            val start = b.u16()
            val steps = b.u8()
            val flags = b.u8()
            val done = Integer.bitCount(b.u16())
            Result(date, start, steps, done, star = flags and 1 != 0, finishedAt = b.u16().takeIf { it != 0xFFFF })
        }
    }

    /** The value of the standard Current Time characteristic. */
    fun currentTime(now: LocalDateTime): ByteArray = buffer(10)
        .putShort(now.year.toShort()).put(now.monthValue.toByte()).put(now.dayOfMonth.toByte())
        .put(now.hour.toByte()).put(now.minute.toByte()).put(now.second.toByte())
        .put(now.dayOfWeek.value.toByte()).put((now.nano / 1_000_000 * 256 / 1000).toByte()).put(0).array()
}

/** Adds what the watch reports to what the phone knows; the watch only keeps the last 16. */
fun mergeResults(known: List<Result>, reported: List<Result>): List<Result> =
    (known + reported).associateBy { it.date to it.start }.values.sortedWith(compareBy({ it.date }, { it.start }))
