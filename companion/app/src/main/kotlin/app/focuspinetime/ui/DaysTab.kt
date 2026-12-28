package app.focuspinetime.ui

import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.DatePickerDialog
import androidx.compose.material3.DateRangePicker
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimePicker
import androidx.compose.material3.rememberDateRangePickerState
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import app.focuspinetime.R
import app.focuspinetime.core.DateRange
import app.focuspinetime.core.DaySchedule
import app.focuspinetime.core.Settings
import app.focuspinetime.core.hhmm
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.time.format.FormatStyle
import java.time.format.TextStyle

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DaysTab(settings: Settings, change: ((Settings) -> Settings) -> Unit) {
    var timeFor by rememberSaveable { mutableStateOf<Int?>(null) }
    var addingHolidays by rememberSaveable { mutableStateOf(false) }
    val locale = locale()

    fun day(number: Int) = settings.week[number] ?: DaySchedule(enabled = false)
    fun setDay(number: Int, day: DaySchedule) = change { it.copy(week = it.week + (number to day)) }

    Section(stringResource(R.string.days_help)) {
        for (number in 1..7) {
            val day = day(number)
            val name = weekdayName(number, locale, TextStyle.FULL)
            LabeledRow(Modifier.heightIn(min = 48.dp), text = { Text(name) }) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    if (day.enabled) {
                        val description = "$name: " + stringResource(R.string.leave_at, day.leave.hhmm())
                        TextButton(
                            onClick = { timeFor = number },
                            modifier = Modifier.semantics { contentDescription = description },
                        ) { Text(day.leave.hhmm()) }
                    }
                    Switch(
                        checked = day.enabled, onCheckedChange = { setDay(number, day.copy(enabled = it)) },
                        modifier = Modifier.semantics { contentDescription = name },
                    )
                }
            }
        }
    }
    Section(stringResource(R.string.holidays)) {
        val format = DateTimeFormatter.ofLocalizedDate(FormatStyle.MEDIUM).withLocale(locale)
        for (range in settings.holidays) {
            LabeledRow(text = { Text("${LocalDate.parse(range.from).format(format)} – ${LocalDate.parse(range.to).format(format)}") }) {
                TextButton(onClick = { change { it.copy(holidays = it.holidays - range) } }) { Text(stringResource(R.string.delete)) }
            }
        }
        OutlinedButton(onClick = { addingHolidays = true }) { Text(stringResource(R.string.add_holidays)) }
        val title = stringResource(R.string.public_holidays)
        LabeledRow(text = { Text(title) }) {
            Switch(
                checked = settings.publicHolidays, onCheckedChange = { on -> change { it.copy(publicHolidays = on) } },
                modifier = Modifier.semantics { contentDescription = title },
            )
        }
    }

    timeFor?.let { number ->
        val day = day(number)
        val time = rememberTimePickerState(day.leave / 60, day.leave % 60, is24Hour = true)
        AlertDialog(
            onDismissRequest = { timeFor = null },
            title = { Text(weekdayName(number, locale, TextStyle.FULL)) },
            text = { TimePicker(time) },
            confirmButton = {
                Button(onClick = {
                    setDay(number, day.copy(leave = time.hour * 60 + time.minute))
                    timeFor = null
                }) { Text(stringResource(R.string.done)) }
            },
            dismissButton = { TextButton(onClick = { timeFor = null }) { Text(stringResource(R.string.cancel)) } },
        )
    }
    if (addingHolidays) {
        val dates = rememberDateRangePickerState()
        DatePickerDialog(
            onDismissRequest = { addingHolidays = false },
            confirmButton = {
                TextButton(enabled = dates.selectedStartDateMillis != null, onClick = {
                    val from = checkNotNull(dates.selectedStartDateMillis)
                    val range = DateRange(isoDate(from), isoDate(dates.selectedEndDateMillis ?: from))
                    change { s -> s.copy(holidays = (s.holidays + range).distinct().sortedBy { it.from }) }
                    addingHolidays = false
                }) { Text(stringResource(R.string.done)) }
            },
            dismissButton = { TextButton(onClick = { addingHolidays = false }) { Text(stringResource(R.string.cancel)) } },
        ) { DateRangePicker(dates, title = null) }
    }
}

/** The picker works in UTC. */
private fun isoDate(millis: Long): String = Instant.ofEpochMilli(millis).atZone(ZoneOffset.UTC).toLocalDate().toString()
