package app.focuspinetime

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.content.Context
import android.util.Log
import app.focuspinetime.core.Firmware
import app.focuspinetime.core.FirmwareUpdate
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.UpdateLink
import app.focuspinetime.core.WatchLink
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.channels.ReceiveChannel
import kotlinx.coroutines.delay
import kotlinx.coroutines.withTimeout
import kotlinx.coroutines.withTimeoutOrNull
import java.util.UUID

/** A request that the watch answered with an error, or a link that broke ([status] < 0). */
class GattException(val status: Int) : Exception("GATT status $status")

/** One Bluetooth connection with suspending calls. Use from one coroutine at a time. */
@SuppressLint("MissingPermission") // Bridge checks it
class Gatt private constructor(private val events: Channel<Event>) : WatchLink, UpdateLink {
    private class Event(val kind: Kind, val status: Int, val value: ByteArray = ByteArray(0), val number: Int = 0)
    private enum class Kind { CONNECTED, DISCONNECTED, MTU, SERVICES, READ, WRITE, SUBSCRIBED }

    private lateinit var gatt: BluetoothGatt

    override var maxWrite = 20
        private set

    private val changes = Channel<Unit>(Channel.CONFLATED)

    /** Receives when something was tapped on the watch, after [subscribe]. Closed when the connection ends. */
    val taps: ReceiveChannel<Unit> get() = changes

    private val updateAnswers = Channel<ByteArray>(Channel.UNLIMITED)

    private suspend fun await(kind: Kind, timeoutMs: Long = 15_000): Event = try {
        withTimeout(timeoutMs) {
            var event = events.receive()
            while (event.kind != kind) {
                // Its status is a link error, from another number range than the answers of the watch
                if (event.kind == Kind.DISCONNECTED) throw GattException(LINK_LOST)
                event = events.receive()
            }
            if (event.status != BluetoothGatt.GATT_SUCCESS) throw GattException(event.status)
            event
        }
    } catch (e: TimeoutCancellationException) {
        throw GattException(LINK_LOST)
    }

    private fun check(started: Boolean) {
        if (!started) throw GattException(LINK_LOST)
    }

    private fun find(service: UUID, characteristic: UUID): BluetoothGattCharacteristic =
        gatt.getService(service)?.getCharacteristic(characteristic) ?: throw GattException(NOT_THERE)

    /**
     * @param fresh ask the watch for its services even if Android remembers them: a new firmware may have others.
     *   Android has no official call for that.
     */
    suspend fun discover(fresh: Boolean) {
        if (fresh) {
            runCatching { BluetoothGatt::class.java.getMethod("refresh").invoke(gatt) }
                .onFailure { Log.w("Gatt", "Can't refresh: ${it.javaClass.simpleName}") }
            delay(500)
        }
        check(gatt.requestMtu(247))
        maxWrite = await(Kind.MTU).number - 3
        check(gatt.discoverServices())
        await(Kind.SERVICES)
    }

    fun has(service: UUID): Boolean = gatt.getService(service) != null

    suspend fun read(service: UUID, characteristic: UUID): ByteArray {
        check(gatt.readCharacteristic(find(service, characteristic)))
        return await(Kind.READ).value
    }

    suspend fun write(
        service: UUID, characteristic: UUID, value: ByteArray, type: Int = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT,
    ) {
        val started = gatt.writeCharacteristic(find(service, characteristic), value, type)
        check(started == BluetoothStatusCodes.SUCCESS)
        await(Kind.WRITE)
    }

    suspend fun subscribe() = subscribe(Protocol.SERVICE, Protocol.PROGRESS)

    private suspend fun subscribe(service: UUID, uuid: UUID) {
        val characteristic = find(service, uuid)
        check(gatt.setCharacteristicNotification(characteristic, true))
        val descriptor = characteristic.getDescriptor(NOTIFICATIONS) ?: throw GattException(NOT_THERE)
        check(gatt.writeDescriptor(descriptor, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == BluetoothStatusCodes.SUCCESS)
        await(Kind.SUBSCRIBED)
    }

    override suspend fun progress() = read(Protocol.SERVICE, Protocol.PROGRESS)
    override suspend fun status() = read(Protocol.SERVICE, Protocol.STATUS)
    override suspend fun results() = read(Protocol.SERVICE, Protocol.RESULTS)
    override suspend fun command(bytes: ByteArray) = write(Protocol.SERVICE, Protocol.COMMAND, bytes)
    override suspend fun time(bytes: ByteArray) = write(Protocol.TIME_SERVICE, Protocol.CURRENT_TIME, bytes)

    suspend fun install(firmware: Firmware, onProgress: (Float) -> Unit) {
        gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
        subscribe(FirmwareUpdate.SERVICE, FirmwareUpdate.CONTROL)
        FirmwareUpdate.run(this, firmware, onProgress)
    }

    override suspend fun control(bytes: ByteArray) = write(FirmwareUpdate.SERVICE, FirmwareUpdate.CONTROL, bytes)

    override suspend fun packet(bytes: ByteArray) = write(
        FirmwareUpdate.SERVICE, FirmwareUpdate.DATA, bytes, BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE,
    )

    override suspend fun answer(): ByteArray =
        withTimeoutOrNull(60_000) { updateAnswers.receiveCatching().getOrNull() } ?: throw GattException(LINK_LOST)

    override suspend fun restart(bytes: ByteArray) {
        try {
            control(bytes)
        } catch (e: GattException) {
            if (e.status != LINK_LOST) throw e
        }
    }

    /** Rare radio contact while there is nothing to send: saves both batteries. */
    fun relax(on: Boolean) {
        gatt.requestConnectionPriority(
            if (on) BluetoothGatt.CONNECTION_PRIORITY_LOW_POWER else BluetoothGatt.CONNECTION_PRIORITY_BALANCED,
        )
    }

    fun close() {
        gatt.disconnect()
        gatt.close()
    }

    companion object {
        const val LINK_LOST = -1
        const val NOT_THERE = -2

        /** The standard descriptor that switches notifications on. */
        private val NOTIFICATIONS: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        /** @param patient wait until the watch comes near, as long as [timeoutMs]; otherwise it has to be near now */
        suspend fun connect(context: Context, device: BluetoothDevice, patient: Boolean, timeoutMs: Long): Gatt {
            val events = Channel<Event>(Channel.UNLIMITED)
            val connection = Gatt(events)
            connection.gatt = device.connectGatt(context, patient, object : BluetoothGattCallback() {
                override fun onConnectionStateChange(gatt: BluetoothGatt, status: Int, newState: Int) {
                    val connected = newState == BluetoothProfile.STATE_CONNECTED
                    if (!connected) {
                        connection.changes.close()
                        connection.updateAnswers.close()
                    }
                    events.trySend(Event(if (connected) Kind.CONNECTED else Kind.DISCONNECTED, BluetoothGatt.GATT_SUCCESS))
                }

                override fun onMtuChanged(gatt: BluetoothGatt, mtu: Int, status: Int) {
                    events.trySend(Event(Kind.MTU, status, number = mtu))
                }

                override fun onServicesDiscovered(gatt: BluetoothGatt, status: Int) {
                    events.trySend(Event(Kind.SERVICES, status))
                }

                override fun onDescriptorWrite(gatt: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
                    events.trySend(Event(Kind.SUBSCRIBED, status))
                }

                override fun onCharacteristicChanged(
                    gatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, value: ByteArray,
                ) {
                    if (characteristic.uuid == FirmwareUpdate.CONTROL) connection.updateAnswers.trySend(value)
                    else connection.changes.trySend(Unit)
                }

                override fun onCharacteristicRead(
                    gatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, value: ByteArray, status: Int,
                ) {
                    events.trySend(Event(Kind.READ, status, value))
                }

                override fun onCharacteristicWrite(
                    gatt: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int,
                ) {
                    events.trySend(Event(Kind.WRITE, status))
                }
            }, BluetoothDevice.TRANSPORT_LE) ?: throw GattException(LINK_LOST)
            try {
                connection.await(Kind.CONNECTED, timeoutMs)
            } catch (e: Exception) {
                connection.close()
                throw e
            }
            return connection
        }
    }
}
