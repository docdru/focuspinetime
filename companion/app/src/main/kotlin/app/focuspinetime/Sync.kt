package app.focuspinetime

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.os.ParcelUuid
import android.util.Log
import androidx.core.content.ContextCompat
import app.focuspinetime.core.Planner
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.mergeResults
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.callbackFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull
import java.time.LocalDate
import java.time.LocalDateTime

sealed interface SyncState {
    data object Idle : SyncState
    enum class Working : SyncState { SEARCHING, CONNECTING, PAIRING, SENDING }

    /** [code] is the watch's error for [Reason.REJECTED]. */
    data class Failed(val reason: Reason, val code: Int = 0) : SyncState
    enum class Reason { BLUETOOTH_OFF, NOT_FOUND, UNREACHABLE, PAIRING, WRONG_FIRMWARE, REJECTED }
}

private class SyncFailure(val state: SyncState.Failed) : Exception(state.reason.name) {
    constructor(reason: SyncState.Reason, code: Int = 0) : this(SyncState.Failed(reason, code))
}

/** Finds the watch, pairs with it, sets its time, sends the plan and fetches the results. */
@SuppressLint("MissingPermission") // see allowed()
class Sync(private val context: Context, private val store: Store) {
    private val current = MutableStateFlow<SyncState>(SyncState.Idle)
    val state: StateFlow<SyncState> = current
    private val oneAtATime = Mutex()
    private val adapter get() = context.getSystemService(BluetoothManager::class.java).adapter

    fun allowed(): Boolean = PERMISSIONS.all { context.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }

    /** First contact: looks for a watch nearby and pairs with it. */
    suspend fun connectNew() = run(quiet = false) {
        current.value = SyncState.Working.SEARCHING
        val device = withTimeoutOrNull(20_000) { scan().first() } ?: throw SyncFailure(SyncState.Reason.NOT_FOUND)
        exchange(device)
    }

    /** @param quiet for background runs: don't leave an error on the screen when the watch is out of reach */
    suspend fun send(quiet: Boolean = false) {
        val address = store.state.value.watch ?: return
        run(quiet) { exchange(adapter.getRemoteDevice(address)) }
    }

    fun forget() {
        store.update { it.copy(watch = null, sentPlanId = null, lastContact = null) }
        current.value = SyncState.Idle
    }

    private suspend fun run(quiet: Boolean, work: suspend () -> Unit) = oneAtATime.withLock {
        if (!allowed()) return@withLock
        val end = try {
            if (adapter?.isEnabled != true) throw SyncFailure(SyncState.Reason.BLUETOOTH_OFF)
            work()
            SyncState.Idle
        } catch (e: SyncFailure) {
            e.state
        } catch (e: GattException) {
            Log.w(TAG, "Exchange failed: ${e.message}")
            when {
                e.status == Gatt.NOT_THERE -> SyncState.Failed(SyncState.Reason.WRONG_FIRMWARE)
                e.status in WATCH_ERRORS -> SyncState.Failed(SyncState.Reason.REJECTED, e.status)
                e.status in PAIRING_ERRORS -> SyncState.Failed(SyncState.Reason.PAIRING)
                else -> SyncState.Failed(SyncState.Reason.UNREACHABLE)
            }
        } finally {
            current.value = SyncState.Idle // also when cancelled
        }
        if (!quiet) current.value = end
    }

    private suspend fun exchange(device: BluetoothDevice) {
        current.value = SyncState.Working.CONNECTING
        val gatt = Gatt.connect(context, device)
        try {
            gatt.discover()
            if (!gatt.has(Protocol.SERVICE)) throw SyncFailure(SyncState.Reason.WRONG_FIRMWARE)
            if (device.bondState != BluetoothDevice.BOND_BONDED) {
                current.value = SyncState.Working.PAIRING
                pair(device)
            }
            current.value = SyncState.Working.SENDING
            if (Protocol.decodeStatus(gatt.read(Protocol.SERVICE, Protocol.STATUS)).version != Protocol.VERSION) {
                throw SyncFailure(SyncState.Reason.WRONG_FIRMWARE)
            }
            store.update { it.copy(watch = device.address) }

            gatt.write(Protocol.TIME_SERVICE, Protocol.CURRENT_TIME, Protocol.currentTime(LocalDateTime.now()))
            val results = Protocol.decodeResults(gatt.read(Protocol.SERVICE, Protocol.RESULTS))
            store.update { it.copy(results = mergeResults(it.results, results)) }

            val entries = Planner.entries(LocalDate.now(), store.state.value.settings)
            val id = Protocol.planId(entries)
            if (Protocol.decodeStatus(gatt.read(Protocol.SERVICE, Protocol.STATUS)).planId != id) {
                for (command in Protocol.transfer(Protocol.encodePlan(entries, id), gatt.maxWrite)) {
                    gatt.write(Protocol.SERVICE, Protocol.COMMAND, command)
                }
            }
            store.update { it.copy(sentPlanId = id, lastContact = System.currentTimeMillis()) }
        } finally {
            gatt.close()
        }
    }

    private fun scan() = callbackFlow {
        val scanner = adapter.bluetoothLeScanner ?: throw SyncFailure(SyncState.Reason.BLUETOOTH_OFF)
        val callback = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                trySend(result.device)
            }

            override fun onScanFailed(errorCode: Int) {
                Log.w(TAG, "Scan failed: $errorCode")
                close(SyncFailure(SyncState.Reason.NOT_FOUND))
            }
        }
        scanner.startScan(
            listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(Protocol.SERVICE)).build()),
            ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), callback,
        )
        awaitClose { scanner.stopScan(callback) }
    }

    /** Android asks for the six-digit code itself. */
    private suspend fun pair(device: BluetoothDevice) {
        val states = callbackFlow {
            val receiver = object : BroadcastReceiver() {
                override fun onReceive(context: Context, intent: Intent) {
                    val changed = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
                    if (changed?.address == device.address) {
                        trySend(intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.ERROR))
                    }
                }
            }
            // Sent by the Bluetooth stack, which is not this app, hence exported
            ContextCompat.registerReceiver(
                context, receiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED), ContextCompat.RECEIVER_EXPORTED,
            )
            if (!device.createBond()) close(SyncFailure(SyncState.Reason.PAIRING))
            awaitClose { context.unregisterReceiver(receiver) }
        }
        val end = withTimeoutOrNull(60_000) { states.first { it != BluetoothDevice.BOND_BONDING } }
        if (end != BluetoothDevice.BOND_BONDED) throw SyncFailure(SyncState.Reason.PAIRING)
    }

    companion object {
        private const val TAG = "Sync"
        val PERMISSIONS = arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        private val WATCH_ERRORS = 0x91..0x9F

        /** GATT: insufficient authentication, authorization, key size, encryption; Android: no or weak pairing. */
        private val PAIRING_ERRORS = setOf(0x05, 0x08, 0x0C, 0x0F, 0x89, 0x8D)
    }
}
