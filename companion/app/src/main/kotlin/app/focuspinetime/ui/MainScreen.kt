package app.focuspinetime.ui

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import android.text.format.DateUtils
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import app.focuspinetime.Bridge
import app.focuspinetime.BridgeService
import app.focuspinetime.Phase
import app.focuspinetime.Problem
import app.focuspinetime.R
import app.focuspinetime.ServerAccess
import app.focuspinetime.Software
import app.focuspinetime.State
import app.focuspinetime.Status
import app.focuspinetime.Store
import app.focuspinetime.WatchPairing
import app.focuspinetime.core.Server
import app.focuspinetime.core.ServerException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** The whole app: connect the server, connect the watch, allow background work, see that it works. */
@Composable
fun MainScreen(store: Store, bridge: Bridge) {
    val state by store.state.collectAsStateWithLifecycle()
    val status by bridge.status.collectAsStateWithLifecycle()
    val software by bridge.software.collectAsStateWithLifecycle()
    val colors = if (isSystemInDarkTheme()) {
        darkColorScheme(primary = Color(0xFFF5C542), onPrimary = Color(0xFF2B2100))
    } else {
        lightColorScheme(primary = Color(0xFF6B5200))
    }
    MaterialTheme(colorScheme = colors) {
        Surface(Modifier.fillMaxSize()) {
            Column(
                Modifier.safeDrawingPadding().imePadding().verticalScroll(rememberScrollState()).padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp),
            ) {
                Text(stringResource(R.string.app_name), style = MaterialTheme.typography.headlineMedium)
                if (state.complete) {
                    StatusSection(state, status, bridge)
                    SoftwareSection(software, bridge)
                }
                ServerSection(state, store)
                WatchSection(state, store, bridge)
                if (state.complete) BatterySection()
            }
        }
    }
}

@Composable
private fun Section(title: String, content: @Composable ColumnScope.() -> Unit) {
    Card(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            content()
        }
    }
}

@Composable
private fun ErrorText(text: String) = Text(text, color = MaterialTheme.colorScheme.error)

@Composable
private fun StatusSection(state: State, status: Status, bridge: Bridge) {
    val context = LocalContext.current
    val title = when (status.phase) {
        Phase.STOPPED -> R.string.phase_stopped
        Phase.NOT_ALLOWED -> R.string.permission_needed
        Phase.BLUETOOTH_OFF -> R.string.error_bluetooth_off
        Phase.WAITING_FOR_WATCH -> R.string.phase_waiting
        Phase.WORKING -> if (status.problem == null) R.string.phase_working else R.string.phase_trying
        Phase.UP_TO_DATE -> R.string.phase_up_to_date
    }
    Section(stringResource(title)) {
        status.problem?.let { ErrorText(problemText(it)) }
        state.upToDateAt?.let {
            Text(stringResource(R.string.last_contact, DateUtils.getRelativeTimeSpanString(it).toString()))
        }
        if (status.phase != Phase.UP_TO_DATE) {
            TextButton({ BridgeService.start(context); bridge.nudge() }) { Text(stringResource(R.string.try_now)) }
        }
    }
}

/** Only there when the watch has older software than this app brings along. */
@Composable
private fun SoftwareSection(software: Software, bridge: Bridge) {
    if (!software.outdated && software.problem == null) return
    Section(stringResource(R.string.software)) {
        val progress = software.progress
        if (progress != null) {
            Text(stringResource(R.string.software_installing, (progress * 100).toInt()))
            LinearProgressIndicator({ progress }, Modifier.fillMaxWidth())
            return@Section
        }
        software.problem?.let {
            ErrorText(
                stringResource(
                    when (it) {
                        Software.Problem.BATTERY_LOW -> R.string.software_battery
                        Software.Problem.ROUTINE_RUNS -> R.string.software_routine
                        Software.Problem.FAILED -> R.string.software_failed
                    },
                ),
            )
        }
        Text(stringResource(R.string.software_help))
        Button({ bridge.install() }, enabled = software.outdated) { Text(stringResource(R.string.software_install)) }
    }
}

@Composable
private fun problemText(problem: Problem): String = when (problem) {
    is Problem.Server -> serverText(problem.reason)
    is Problem.Rejected -> stringResource(R.string.error_rejected, problem.code)
    Problem.Watch.WRONG_FIRMWARE -> stringResource(R.string.error_wrong_firmware)
    Problem.Watch.PAIRING_LOST -> stringResource(R.string.error_pairing)
    Problem.Watch.FAILED -> stringResource(R.string.error_watch_failed)
}

@Composable
private fun serverText(reason: ServerException.Reason): String = stringResource(
    when (reason) {
        ServerException.Reason.BAD_ADDRESS -> R.string.server_bad_address
        ServerException.Reason.OFFLINE -> R.string.server_offline
        ServerException.Reason.NOT_THE_SERVER -> R.string.server_not_there
        ServerException.Reason.WRONG_CODE -> R.string.server_wrong_code
        ServerException.Reason.TOO_MANY_TRIES -> R.string.server_too_many_tries
        ServerException.Reason.REMOVED -> R.string.server_removed
        ServerException.Reason.FAILED -> R.string.server_failed
    },
)

@Composable
private fun ServerSection(state: State, store: Store) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<ServerException.Reason?>(null) }

    Section(stringResource(R.string.server)) {
        val access = state.server
        if (access != null) {
            Text(stringResource(R.string.server_connected, state.child))
            TextButton(
                enabled = !busy,
                onClick = {
                    busy = true
                    scope.launch {
                        withContext(Dispatchers.IO) {
                            // Without the server the access stays on its admin page, where it can be removed too
                            runCatching { Server(access.address, access.token).unpair() }
                        }
                        store.update { it.copy(server = null, child = "", upToDateAt = null) }
                        busy = false
                    }
                },
            ) { Text(stringResource(R.string.server_disconnect)) }
            return@Section
        }

        var address by rememberSaveable { mutableStateOf("") }
        var code by rememberSaveable { mutableStateOf("") }
        Text(stringResource(R.string.server_help))
        OutlinedTextField(
            address, { address = it; error = null }, Modifier.fillMaxWidth(), singleLine = true,
            label = { Text(stringResource(R.string.server_address)) },
            keyboardOptions = KeyboardOptions(KeyboardCapitalization.None, autoCorrectEnabled = false, KeyboardType.Uri),
        )
        OutlinedTextField(
            code, { typed -> code = typed.filter { it in '0'..'9' }.take(6); error = null }, Modifier.fillMaxWidth(), singleLine = true,
            label = { Text(stringResource(R.string.server_code)) },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
        )
        error?.let { ErrorText(serverText(it)) }
        if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
        Button(
            enabled = !busy && address.isNotBlank() && code.length == 6,
            onClick = {
                busy = true
                error = null
                scope.launch {
                    try {
                        val normalized = Server.normalized(address)
                        val version = context.packageManager.getPackageInfo(context.packageName, 0).versionName.orEmpty()
                        val paired = withContext(Dispatchers.IO) { Server(normalized).pair(code, Build.MODEL, version) }
                        store.update { it.copy(server = ServerAccess(normalized, paired.token), child = paired.child) }
                        code = ""
                        BridgeService.start(context)
                    } catch (e: ServerException) {
                        error = e.reason
                    }
                    busy = false
                }
            },
        ) { Text(stringResource(R.string.connect)) }
    }
}

@Composable
private fun WatchSection(state: State, store: Store, bridge: Bridge) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var step by remember { mutableStateOf<WatchPairing.Step?>(null) }
    var error by remember { mutableStateOf<Int?>(null) }

    fun pair() {
        error = null
        step = WatchPairing.Step.SEARCHING
        scope.launch {
            try {
                val address = WatchPairing(context.applicationContext).run { step = it }
                store.update { it.copy(watch = address) }
                BridgeService.start(context)
            } catch (e: WatchPairing.FailedException) {
                error = when (e.failure) {
                    WatchPairing.Failure.BLUETOOTH_OFF -> R.string.error_bluetooth_off
                    WatchPairing.Failure.NOT_FOUND -> R.string.error_not_found
                    WatchPairing.Failure.UNREACHABLE -> R.string.error_unreachable
                    WatchPairing.Failure.PAIRING -> R.string.error_pairing
                    WatchPairing.Failure.WRONG_FIRMWARE -> R.string.error_wrong_firmware
                }
            } finally {
                step = null
            }
        }
    }

    // The notification is asked for too, but the bridge works without it
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        if (bridge.allowed()) pair() else error = R.string.permission_needed
    }

    Section(stringResource(R.string.watch)) {
        if (state.watch != null) {
            Text(stringResource(R.string.watch_connected))
            TextButton({ store.update { it.copy(watch = null, upToDateAt = null) } }) {
                Text(stringResource(R.string.watch_disconnect))
            }
            return@Section
        }
        Text(stringResource(R.string.watch_help))
        error?.let { ErrorText(stringResource(it)) }
        step?.let {
            LinearProgressIndicator(Modifier.fillMaxWidth())
            Text(
                stringResource(
                    when (it) {
                        WatchPairing.Step.SEARCHING -> R.string.working_searching
                        WatchPairing.Step.CONNECTING -> R.string.working_connecting
                        WatchPairing.Step.CODE -> R.string.working_pairing
                    },
                ),
            )
        }
        Button(
            enabled = step == null,
            onClick = { ask.launch(WatchPairing.PERMISSIONS + Manifest.permission.POST_NOTIFICATIONS) },
        ) { Text(stringResource(R.string.watch_connect)) }
    }
}

/** Without this exception Android stops the app after a while and doesn't let it start again by itself. */
@Composable
private fun BatterySection() {
    val context = LocalContext.current
    var exempt by remember { mutableStateOf(context.isExempt()) }
    LifecycleResumeEffect(Unit) {
        exempt = context.isExempt()
        onPauseOrDispose { }
    }
    if (exempt) return
    Section(stringResource(R.string.battery)) {
        Text(stringResource(R.string.battery_help))
        Button({ context.askForExemption() }) { Text(stringResource(R.string.battery_allow)) }
    }
}

private fun Context.isExempt() = getSystemService(PowerManager::class.java).isIgnoringBatteryOptimizations(packageName)

@SuppressLint("BatteryLife") // Only against the rules of the Play Store, and a connected device is one of its exceptions
private fun Context.askForExemption() {
    startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.fromParts("package", packageName, null)))
}
