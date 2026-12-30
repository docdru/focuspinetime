package app.focuspinetime.core

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** The watch's side, with the states and the checksum of firmware/src/components/ble/DfuService.cpp. */
private class FakeUpdater : UpdateLink {
    private enum class State { IDLE, START, INIT, DATA, VALIDATE, VALIDATED }

    private var state = State.IDLE
    private val answers = ArrayDeque<ByteArray>()
    private var size = 0
    private var checksum = 0
    private var receipts = 0
    private var packets = 0
    private var stored = ByteArrayOutputStream()
    var loseAt = -1
    var restarted: ByteArray? = null

    override suspend fun control(bytes: ByteArray) {
        when (bytes[0].toInt()) {
            1 -> { assertEquals(State.IDLE, state); assertEquals(4, bytes[1].toInt()); state = State.START }
            2 -> { assertEquals(State.INIT, state); if (bytes[1].toInt() != 0) answer(0x10, 2, 1) }
            3 -> { assertEquals(State.INIT, state); state = State.DATA }
            4 -> { assertEquals(State.VALIDATE, state); if (crc() == checksum) { state = State.VALIDATED; answer(0x10, 4, 1) } else answer(0x10, 4, 5) }
            8 -> receipts = bytes[1].toInt()
            else -> throw AssertionError(bytes[0])
        }
    }

    override suspend fun packet(bytes: ByteArray) {
        val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        when (state) {
            State.START -> { size = b.getInt(8); state = State.INIT; answer(0x10, 1, 1) }
            State.INIT -> checksum = b.getShort(10 + 2 * b.getShort(8)).toInt() and 0xFFFF
            State.DATA -> {
                if (++packets == loseAt) return
                assertTrue(bytes.size <= 20)
                stored.write(bytes)
                val n = stored.size()
                if (packets % receipts == 0 && n != size) answers += ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN).put(0x11).putInt(n).array()
                if (n == size) { answer(0x10, 3, 1); state = State.VALIDATE }
            }
            else -> throw AssertionError(state)
        }
    }

    private fun answer(vararg bytes: Int) {
        answers += ByteArray(bytes.size) { bytes[it].toByte() }
    }

    override suspend fun answer(): ByteArray = answers.removeFirstOrNull() ?: throw UpdateException("No answer")

    override suspend fun restart(bytes: ByteArray) {
        assertEquals(State.VALIDATED, state)
        assertEquals(5, bytes.single().toInt())
        restarted = stored.toByteArray()
    }

    private fun crc(): Int = crc(stored.toByteArray())
}

private fun crc(bytes: ByteArray): Int {
    var crc = 0xFFFF
    for (byte in bytes) {
        crc = (crc shr 8) or (crc shl 8 and 0xFFFF)
        crc = crc xor (byte.toInt() and 0xFF)
        crc = crc xor (crc and 0xFF shr 4)
        crc = crc xor (crc shl 12 and 0xFFFF)
        crc = crc xor (crc and 0xFF shl 5)
    }
    return crc
}

private fun init(image: ByteArray): ByteArray = ByteBuffer.allocate(14).order(ByteOrder.LITTLE_ENDIAN)
    .putShort(0x52).putShort(-1).putInt(-1).putShort(1).putShort(-2).putShort(crc(image).toShort()).array()

private fun zip(vararg files: Pair<String, ByteArray>): ByteArray = ByteArrayOutputStream().also { out ->
    ZipOutputStream(out).use { for ((name, bytes) in files) { it.putNextEntry(ZipEntry(name)); it.write(bytes) } }
}.toByteArray()

private const val MANIFEST = """{"manifest":{"application":{"bin_file":"a.bin","dat_file":"a.dat","init_packet_data":{}},"dfu_version":0.5}}"""

class FirmwareTest {
    private fun firmware(size: Int): Firmware {
        val image = ByteArray(size) { (it * 7).toByte() }
        return Firmware.read(1, zip("a.bin" to image, "a.dat" to init(image), "manifest.json" to MANIFEST.encodeToByteArray()).inputStream())
    }

    @Test fun installs() {
        // Also sizes that end exactly with a packet or a receipt
        for (size in listOf(1, 20, 199, 200, 400, 12_345)) {
            val watch = FakeUpdater()
            val seen = mutableListOf<Float>()
            val firmware = firmware(size)
            runBlocking { FirmwareUpdate.run(watch, firmware) { seen += it } }
            assertArrayEquals(firmware.image, watch.restarted)
            assertEquals(seen.sorted(), seen)
            assertEquals(1f, seen.last())
        }
    }

    @Test fun aLostPacketEndsTheUpdate() {
        for (lost in listOf(3, 20, 25)) {
            val watch = FakeUpdater().apply { loseAt = lost }
            assertThrows(UpdateException::class.java) { runBlocking { FirmwareUpdate.run(watch, firmware(500)) {} } }
            assertNull(watch.restarted)
        }
    }

    @Test fun aWrongChecksumIsNotStarted() {
        val good = firmware(500)
        val bad = Firmware(1, good.image, init(ByteArray(3)))
        val watch = FakeUpdater()
        assertThrows(UpdateException::class.java) { runBlocking { FirmwareUpdate.run(watch, bad) {} } }
        assertNull(watch.restarted)
    }

    @Test fun files() {
        for (bad in listOf(ByteArray(0), zip("a.bin" to ByteArray(3)), zip("manifest.json" to MANIFEST.encodeToByteArray()))) {
            assertThrows(IllegalArgumentException::class.java) { Firmware.read(1, bad.inputStream()) }
        }
    }

    @Test fun versions() {
        assertEquals(202612291015, Firmware.versionOf("FocusPineTime 202612291015".encodeToByteArray()))
        assertNull(Firmware.versionOf("InfiniTime".encodeToByteArray()))
    }

    /** The file of a real build, only when asked for: TEST_FIRMWARE=….zip */
    @Test fun realFile() {
        val file = File(System.getenv("TEST_FIRMWARE") ?: return)
        val firmware = Firmware.read(1, file.inputStream())
        assertFalse(firmware.image.isEmpty())
        val watch = FakeUpdater()
        runBlocking { FirmwareUpdate.run(watch, firmware) {} }
        assertArrayEquals(firmware.image, watch.restarted)
    }
}
