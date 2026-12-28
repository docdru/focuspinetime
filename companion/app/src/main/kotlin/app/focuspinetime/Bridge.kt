package app.focuspinetime

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.util.Log
import app.focuspinetime.core.Exchange
import app.focuspinetime.core.Known
import app.focuspinetime.core.NotKeptException
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.Server
import app.focuspinetime.core.ServerException
import app.focuspinetime.core.Wanted
import app.focuspinetime.core.WrongFirmwareException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.onStart
import kotlinx.coroutines.launch
import kotlinx.coroutines.selects.select
import kotlinx.coroutines.withTimeoutOrNull
import java.time.LocalDateTime
import kotlin.time.Duration.Companion.minutes
import kotlin.time.TimeSource

/** What keeps the watch from being up to date. */
sealed interface Problem {
    data class Server(val reason: ServerException.Reason) : Problem
    enum class Watch : Problem { WRONG_FIRMWARE, PAIRING_LOST, FAILED }

    /** [code] is the watch's error, see protocol/PROTOCOL.md. */
    data class Rejected(val code: Int) : Problem
}

enum class Phase { STOPPED, NOT_ALLOWED, BLUETOOTH_OFF, WAITING_FOR_WATCH, WORKING, UP_TO_DATE }

data class Status(val phase: Phase, val problem: Problem? = null)

/**
 * Keeps the watch and the server together, for as long as [run] runs. The connection to the watch
 * stays open while it is near, and a request to the server waits for changes, so that they are on
 * the watch within seconds. Everything the watch needs is stored on the watch: without the phone
 * or the server it goes on for 14 days.
 */
@SuppressLint("MissingPermission") // see allowed()
class Bridge(private val context: Context, private val store: Store) {
    private val current = MutableStateFlow(Status(Phase.STOPPED))
    val status: StateFlow<Status> = current
    private val nudges = Channel<Unit>(Channel.CONFLATED)
    private val adapter: BluetoothAdapter? get() = context.getSystemService(BluetoothManager::class.java).adapter

    /** Requests can't be interrupted. Here an abandoned one ends by itself. */
    private val requests = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    fun allowed(): Boolean = WatchPairing.PERMISSIONS.all { context.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }

    /** Don't wait for the next try. */
    fun nudge() {
        nudges.trySend(Unit)
    }

    suspend fun run() {
        try {
            combine(store.state.map { it.server to it.watch }.distinctUntilChanged(), bluetoothOn(), ::Pair)
                .collectLatest { (peers, on) ->
                    val (server, watch) = peers
                    val phase = when {
                        server == null || watch == null -> Phase.STOPPED
                        !allowed() -> Phase.NOT_ALLOWED
                        !on -> Phase.BLUETOOTH_OFF
                        else -> null
                    }
                    if (phase != null) current.value = Status(phase)
                    else keepTogether(Server(server!!.address, server.token), watch!!)
                }
        } finally {
            current.value = Status(Phase.STOPPED)
        }
    }

    private fun bluetoothOn(): Flow<Boolean> =
        context.broadcasts(IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED)).map { }.onStart { emit(Unit) }
            .map { adapter?.isEnabled == true }.distinctUntilChanged()

    private suspend fun keepTogether(server: Server, address: String): Nothing {
        val pause = Pause()
        var problem: Problem? = null
        while (true) {
            current.value = Status(Phase.WAITING_FOR_WATCH, problem)
            val since = TimeSource.Monotonic.markNow()
            val gatt = try {
                Gatt.connect(context, adapter!!.getRemoteDevice(address), patient = true, PATIENCE_MS)
            } catch (e: GattException) {
                // Out of reach is normal: the child is at school. Only quick failures need a longer pause.
                if (since.elapsedNow() > 1.minutes) pause.reset()
                pause.sleep()
                continue
            }
            try {
                gatt.discover()
                if (!gatt.has(Protocol.SERVICE)) throw WrongFirmwareException()
                gatt.subscribe()
                whileConnected(server, gatt) {
                    pause.reset()
                    problem = null
                }
            } catch (e: GattException) {
                if (e.status != Gatt.LINK_LOST) {
                    Log.w(TAG, "Exchange failed: ${e.message}")
                    problem = problemOf(e)
                }
            } catch (e: WrongFirmwareException) {
                problem = Problem.Watch.WRONG_FIRMWARE
            } catch (e: NotKeptException) {
                problem = Problem.Watch.FAILED
            } finally {
                gatt.close()
                // Not waited for. If it fails, the server notices the silence.
                requests.launch { runCatching { server.progress(0, null) } }
            }
            current.value = Status(Phase.WAITING_FOR_WATCH, problem)
            pause.sleep()
        }
    }

    /** Ends with an exception when the connection ends. */
    private suspend fun whileConnected(server: Server, gatt: Gatt, onSuccess: () -> Unit): Nothing {
        val pause = Pause()
        while (true) {
            try {
                current.value = Status(Phase.WORKING)
                gatt.relax(false)
                val wanted = Exchange.run(gatt, LocalDateTime.now()) { planId, results -> request { server.sync(planId, results) } }
                gatt.relax(true)
                store.update { it.copy(child = wanted.child, upToDateAt = System.currentTimeMillis()) }
                current.value = Status(Phase.UP_TO_DATE)
                pause.reset()
                onSuccess()
                awaitChange(server, gatt, wanted)
            } catch (e: ServerException) {
                Log.w(TAG, "Server: ${e.reason}")
                current.value = Status(Phase.WORKING, Problem.Server(e.reason))
                if (e.reason == ServerException.Reason.REMOVED) {
                    gatt.close()
                    awaitCancellation() // until the parent connects the server again
                }
                gatt.relax(true)
                pause.sleep()
            }
        }
    }

    /**
     * Passes taps on in both directions. Returns when there is something else that is new, on the
     * server or the watch, and once an hour to set the watch's time.
     */
    private suspend fun awaitChange(server: Server, gatt: Gatt, last: Wanted) {
        val status = Exchange.status(gatt)
        val since = TimeSource.Monotonic.markNow()
        while (since.elapsedNow() < 60.minutes) {
            // The server takes this for a sign of life too: while it comes, only the watch asks "is it done?"
            val taps = Exchange.shareTaps(gatt) { p -> request { server.progress(status.planId, p) } }
            if (Exchange.status(gatt) != status) return // out of the door
            val waiting = requests.async { server.wait(Known(last.revision, taps)) }
            val revision = select {
                waiting.onAwait { it.revision }
                gatt.taps.onReceiveCatching { if (it.isClosed) throw GattException(Gatt.LINK_LOST) else last.revision }
            }
            if (revision != last.revision) return
        }
    }

    private suspend fun <T> request(call: () -> T): T = requests.async { call() }.await()

    private fun problemOf(e: GattException): Problem = when (e.status) {
        Gatt.NOT_THERE -> Problem.Watch.WRONG_FIRMWARE
        in WATCH_ERRORS -> Problem.Rejected(e.status)
        in WatchPairing.PAIRING_ERRORS -> Problem.Watch.PAIRING_LOST
        else -> Problem.Watch.FAILED
    }

    /** Longer and longer, up to five minutes. A [nudge] ends it. */
    private inner class Pause {
        private var next = FIRST_PAUSE_MS

        fun reset() {
            next = FIRST_PAUSE_MS
        }

        suspend fun sleep() {
            val nudged = withTimeoutOrNull(next) { nudges.receive() } != null
            next = if (nudged) FIRST_PAUSE_MS else minOf(next * 2, 5 * 60_000L)
        }
    }

    companion object {
        private const val TAG = "Bridge"
        private const val FIRST_PAUSE_MS = 5_000L

        /** Android waits for the watch itself; ask again now and then in case it forgot. */
        private const val PATIENCE_MS = 30 * 60_000L
        private val WATCH_ERRORS = 0x91..0x9F
    }
}
