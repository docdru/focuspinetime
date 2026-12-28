package app.focuspinetime.ui

import android.text.format.DateUtils
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.material3.Button
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import app.focuspinetime.R
import app.focuspinetime.State
import app.focuspinetime.Sync
import app.focuspinetime.SyncState
import app.focuspinetime.core.Day
import app.focuspinetime.core.DayOff
import app.focuspinetime.core.Planner
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.Settings
import app.focuspinetime.core.hhmm
import kotlinx.coroutines.launch
import java.time.LocalDate
import java.time.format.DateTimeFormatter

@Composable
fun WatchTab(state: State, sync: Sync, change: ((Settings) -> Settings) -> Unit) {
    val today = LocalDate.now()
    val days = remember(today, state.settings) { Planner.days(today, state.settings) }
    val planId = remember(days) { Protocol.planId(days.mapNotNull { it.entry }) }
    Connection(state, sync, upToDate = state.sentPlanId == planId)

    val dateFormat = DateTimeFormatter.ofPattern("EEE d MMM", locale())
    if (state.results.isNotEmpty()) {
        Section(stringResource(R.string.last_mornings)) {
            for (r in state.results.takeLast(7).asReversed()) {
                LabeledRow(text = {
                    Text(LocalDate.parse(r.date).format(dateFormat))
                    val finishedAt = r.finishedAt
                    Text(
                        when {
                            r.star -> stringResource(R.string.star)
                            finishedAt != null -> stringResource(R.string.finished_late, finishedAt.hhmm())
                            else -> stringResource(R.string.steps_done, r.doneSteps, r.stepCount)
                        },
                        style = MaterialTheme.typography.bodyMedium,
                    )
                }) {
                    if (r.star) Picture("ui_star", stepColor(7), 40.dp)
                }
            }
        }
    }
    Section(stringResource(R.string.next_days), stringResource(R.string.next_days_help)) {
        for (day in days) DayRow(day, day.date.format(dateFormat), change)
    }
}

@Composable
private fun DayRow(day: Day, name: String, change: ((Settings) -> Settings) -> Unit) {
    val entry = day.entry
    LabeledRow(text = {
        Text(name)
        Text(
            if (entry != null) "${entry.start.hhmm()} – ${entry.leave.hhmm()}" else stringResource(offText(day.off)),
            style = MaterialTheme.typography.bodyMedium,
        )
    }) {
        // Only skipping is decided per day; the other reasons are changed where they were set
        if (entry != null || day.off == DayOff.SKIPPED) {
            Switch(
                checked = entry != null,
                onCheckedChange = { on ->
                    val iso = day.date.toString()
                    val today = LocalDate.now().toString()
                    change { s -> s.copy(skipped = (if (on) s.skipped - iso else s.skipped + iso).filterTo(mutableSetOf()) { it >= today }) }
                },
                modifier = Modifier.semantics { contentDescription = name },
            )
        }
    }
}

private fun offText(off: DayOff?): Int = when (off) {
    DayOff.SKIPPED -> R.string.off_skipped
    DayOff.HOLIDAY -> R.string.off_holiday
    DayOff.PUBLIC_HOLIDAY -> R.string.off_public_holiday
    DayOff.NO_STEPS -> R.string.off_no_steps
    DayOff.TOO_LONG -> R.string.off_too_long
    DayOff.WEEKDAY, null -> R.string.off_weekday
}

@Composable
private fun Connection(state: State, sync: Sync, upToDate: Boolean) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val syncState by sync.state.collectAsStateWithLifecycle()
    var refused by remember { mutableStateOf(false) }
    val start = { scope.launch { if (state.watch == null) sync.connectNew() else sync.send() }; Unit }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { granted ->
        refused = granted.values.any { !it }
        if (!refused) start()
    }
    val working = syncState as? SyncState.Working

    Section(
        if (state.watch == null) stringResource(R.string.connect_title)
        else stringResource(if (upToDate) R.string.up_to_date else R.string.not_sent),
        if (state.watch == null) stringResource(R.string.connect_help) else null,
    ) {
        state.lastContact?.let {
            Text(stringResource(R.string.last_contact, DateUtils.getRelativeDateTimeString(
                context, it, DateUtils.MINUTE_IN_MILLIS, DateUtils.WEEK_IN_MILLIS, 0,
            )))
        }
        if (working != null) {
            Text(stringResource(when (working) {
                SyncState.Working.SEARCHING -> R.string.working_searching
                SyncState.Working.CONNECTING -> R.string.working_connecting
                SyncState.Working.PAIRING -> R.string.working_pairing
                SyncState.Working.SENDING -> R.string.working_sending
            }))
            LinearProgressIndicator(Modifier.fillMaxWidth())
        }
        (syncState as? SyncState.Failed)?.let { Text(errorText(it), color = MaterialTheme.colorScheme.error) }
        if (refused) Text(stringResource(R.string.permission_needed), color = MaterialTheme.colorScheme.error)
        Button(
            onClick = { if (sync.allowed()) start() else ask.launch(Sync.PERMISSIONS) },
            enabled = working == null, modifier = Modifier.fillMaxWidth(),
        ) { Text(stringResource(if (state.watch == null) R.string.connect else R.string.send)) }
        if (state.watch != null) {
            TextButton(onClick = sync::forget, enabled = working == null) { Text(stringResource(R.string.forget)) }
        }
    }
}

@Composable
private fun errorText(failed: SyncState.Failed): String = when (failed.reason) {
    SyncState.Reason.BLUETOOTH_OFF -> stringResource(R.string.error_bluetooth_off)
    SyncState.Reason.NOT_FOUND -> stringResource(R.string.error_not_found)
    SyncState.Reason.UNREACHABLE -> stringResource(R.string.error_unreachable)
    SyncState.Reason.PAIRING -> stringResource(R.string.error_pairing)
    SyncState.Reason.WRONG_FIRMWARE -> stringResource(R.string.error_wrong_firmware)
    SyncState.Reason.REJECTED -> stringResource(R.string.error_rejected, failed.code)
}
