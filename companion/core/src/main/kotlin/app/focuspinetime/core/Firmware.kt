package app.focuspinetime.core

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID
import java.util.zip.ZipInputStream

/** A firmware for the watch, from the zip file that the build makes (Nordic's format for updates). */
class Firmware(
    /** UTC time of its last change as a number, like 202612291015. */
    val version: Long,
    val image: ByteArray,
    /** Nordic's "init packet": tells the watch the checksum. */
    val init: ByteArray,
) {
    companion object {
        /** @throws IllegalArgumentException if this is no such file */
        fun read(version: Long, zip: InputStream): Firmware {
            val files = mutableMapOf<String, ByteArray>()
            ZipInputStream(zip).use { entries ->
                while (true) files[(entries.nextEntry ?: break).name] = entries.readBytes()
            }
            val manifest = files["manifest.json"] ?: throw IllegalArgumentException("No manifest")
            val application = json.decodeFromString<ManifestFile>(manifest.decodeToString()).manifest.application
            return Firmware(
                version,
                requireNotNull(files[application.image]) { "No image" }.also { require(it.isNotEmpty()) },
                requireNotNull(files[application.init]) { "No init packet" }.also { require(it.size in 1..FirmwareUpdate.PACKET) },
            )
        }

        /** The watch's answer in [DeviceInfo.SOFTWARE]. Null = not this project's firmware, or from before it had a version. */
        fun versionOf(software: ByteArray): Long? =
            Regex("FocusPineTime (\\d+)").matchEntire(software.decodeToString())?.groupValues?.get(1)?.toLongOrNull()

        private val json = Json { ignoreUnknownKeys = true }
    }

    @Serializable
    private data class ManifestFile(val manifest: Manifest)

    @Serializable
    private data class Manifest(val application: Application)

    @Serializable
    private data class Application(
        @kotlinx.serialization.SerialName("bin_file") val image: String,
        @kotlinx.serialization.SerialName("dat_file") val init: String,
    )
}

/** Standard services that tell about the watch. */
object DeviceInfo {
    val SERVICE: UUID = UUID.fromString("0000180a-0000-1000-8000-00805f9b34fb")
    val SOFTWARE: UUID = UUID.fromString("00002a28-0000-1000-8000-00805f9b34fb")
    val BATTERY_SERVICE: UUID = UUID.fromString("0000180f-0000-1000-8000-00805f9b34fb")
    val BATTERY_LEVEL: UUID = UUID.fromString("00002a19-0000-1000-8000-00805f9b34fb")
}

/** The update service of the watch. */
interface UpdateLink {
    /** Written with response. */
    suspend fun control(bytes: ByteArray)

    /** Written without response. */
    suspend fun packet(bytes: ByteArray)

    /** The next notification of the control point. Throws when none comes in time. */
    suspend fun answer(): ByteArray

    /** The last command: the watch restarts, so the connection may break before it answers. */
    suspend fun restart(bytes: ByteArray)
}

class UpdateException(message: String) : Exception(message)

/**
 * Installs a firmware with Nordic's old update protocol, as InfiniTime has it (DfuService.cpp). The watch stores the new
 * firmware beside the old one and checks it before it restarts, so an interrupted update changes nothing.
 */
object FirmwareUpdate {
    val SERVICE: UUID = UUID.fromString("00001530-1212-efde-1523-785feabcd123")
    val CONTROL: UUID = UUID.fromString("00001531-1212-efde-1523-785feabcd123")
    val DATA: UUID = UUID.fromString("00001532-1212-efde-1523-785feabcd123")

    /** The watch only takes packets of this size. */
    const val PACKET = 20

    /** The watch confirms every so many packets. More would overrun its buffers. */
    private const val PACKETS_PER_RECEIPT = 10

    private const val START = 1
    private const val INIT = 2
    private const val RECEIVE = 3
    private const val VALIDATE = 4
    private const val ACTIVATE = 5
    private const val RECEIPTS = 8
    private const val RESPONSE = 0x10
    private const val RECEIPT = 0x11
    private const val APPLICATION = 4
    private const val OK = 1

    suspend fun run(link: UpdateLink, firmware: Firmware, onProgress: (Float) -> Unit) {
        val size = firmware.image.size
        link.control(START, APPLICATION)
        link.packet(ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN).putInt(0).putInt(0).putInt(size).array())
        link.expect(START) // after it has erased its memory
        link.control(INIT, 0)
        link.packet(firmware.init)
        link.control(INIT, 1)
        link.expect(INIT)
        link.control(RECEIPTS, PACKETS_PER_RECEIPT)
        link.control(RECEIVE)
        var sent = 0
        var packets = 0
        while (sent < size) {
            val end = minOf(sent + PACKET, size)
            link.packet(firmware.image.copyOfRange(sent, end))
            sent = end
            if (++packets % PACKETS_PER_RECEIPT == 0 && sent < size) {
                val answer = link.answer()
                val received = if (answer.size >= 5 && answer[0].toInt() == RECEIPT) {
                    ByteBuffer.wrap(answer, 1, 4).order(ByteOrder.LITTLE_ENDIAN).int
                } else -1
                if (received != sent) throw UpdateException("The watch has $received of $sent bytes")
                onProgress(sent.toFloat() / size)
            }
        }
        link.expect(RECEIVE)
        link.control(VALIDATE)
        link.expect(VALIDATE)
        onProgress(1f)
        link.restart(byteArrayOf(ACTIVATE.toByte()))
    }

    private suspend fun UpdateLink.control(vararg bytes: Int) = control(ByteArray(bytes.size) { bytes[it].toByte() })

    private suspend fun UpdateLink.expect(command: Int) {
        val answer = answer().map { it.toInt() }
        if (answer != listOf(RESPONSE, command, OK)) throw UpdateException("Answer to $command: $answer")
    }
}
