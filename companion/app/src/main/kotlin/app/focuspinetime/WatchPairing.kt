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
import android.os.ParcelUuid
import android.util.Log
import androidx.core.content.ContextCompat
import app.focuspinetime.core.Exchange
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.WrongFirmwareException
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.callbackFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.onStart
import kotlinx.coroutines.withTimeoutOrNull

/** Broadcasts of the Bluetooth stack, which is not this app, hence exported. */
fun Context.broadcasts(filter: IntentFilter): Flow<Intent> = callbackFlow {
    val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            trySend(intent)
        }
    }
    ContextCompat.registerReceiver(this@broadcasts, receiver, filter, ContextCompat.RECEIVER_EXPORTED)
    awaitClose { unregisterReceiver(receiver) }
}

/** First contact: looks for a watch nearby and pairs with it. */
@SuppressLint("MissingPermission") // the screen asks first
class WatchPairing(private val context: Context) {
    enum class Step { SEARCHING, CONNECTING, CODE }
    enum class Failure { BLUETOOTH_OFF, NOT_FOUND, UNREACHABLE, PAIRING, WRONG_FIRMWARE }
    class FailedException(val failure: Failure) : Exception(failure.name)

    /** @return the watch's Bluetooth address */
    suspend fun run(onStep: (Step) -> Unit): String {
        val adapter = context.getSystemService(BluetoothManager::class.java).adapter
        if (adapter?.isEnabled != true) throw FailedException(Failure.BLUETOOTH_OFF)
        onStep(Step.SEARCHING)
        val device = withTimeoutOrNull(20_000) { scan(adapter.bluetoothLeScanner).first() }
            ?: throw FailedException(Failure.NOT_FOUND)
        onStep(Step.CONNECTING)
        var gatt: Gatt? = null
        try {
            gatt = Gatt.connect(context, device, patient = false, timeoutMs = 30_000)
            gatt.discover(fresh = true)
            if (!gatt.has(Protocol.SERVICE)) throw FailedException(Failure.WRONG_FIRMWARE)
            if (device.bondState != BluetoothDevice.BOND_BONDED) {
                onStep(Step.CODE)
                bond(device)
            }
            Exchange.status(gatt)
            return device.address
        } catch (e: WrongFirmwareException) {
            throw FailedException(Failure.WRONG_FIRMWARE)
        } catch (e: GattException) {
            Log.w("WatchPairing", "Failed: ${e.message}")
            throw FailedException(
                when (e.status) {
                    Gatt.NOT_THERE -> Failure.WRONG_FIRMWARE
                    in PAIRING_ERRORS -> Failure.PAIRING
                    else -> Failure.UNREACHABLE
                },
            )
        } finally {
            gatt?.close()
        }
    }

    private fun scan(scanner: android.bluetooth.le.BluetoothLeScanner?) = callbackFlow {
        if (scanner == null) throw FailedException(Failure.BLUETOOTH_OFF)
        val callback = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                trySend(result.device)
            }

            override fun onScanFailed(errorCode: Int) {
                Log.w("WatchPairing", "Scan failed: $errorCode")
                close(FailedException(Failure.NOT_FOUND))
            }
        }
        scanner.startScan(
            listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(Protocol.SERVICE)).build()),
            ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), callback,
        )
        awaitClose { scanner.stopScan(callback) }
    }

    /** Android asks for the six-digit code itself. */
    private suspend fun bond(device: BluetoothDevice) {
        val end = withTimeoutOrNull(60_000) {
            context.broadcasts(IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED))
                .map { intent ->
                    val changed = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
                    if (changed?.address != device.address) BluetoothDevice.BOND_BONDING
                    else intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.ERROR)
                }
                .onStart { if (!device.createBond()) throw FailedException(Failure.PAIRING) }
                .first { it != BluetoothDevice.BOND_BONDING }
        }
        if (end != BluetoothDevice.BOND_BONDED) throw FailedException(Failure.PAIRING)
    }

    companion object {
        val PERMISSIONS = arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)

        /** GATT: insufficient authentication, authorization, key size, encryption; Android: no or weak pairing. */
        val PAIRING_ERRORS = setOf(0x05, 0x08, 0x0C, 0x0F, 0x89, 0x8D)
    }
}
