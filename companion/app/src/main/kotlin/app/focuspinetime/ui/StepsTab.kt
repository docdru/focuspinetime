package app.focuspinetime.ui

import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.unit.dp
import app.focuspinetime.R
import app.focuspinetime.core.Icons
import app.focuspinetime.core.Protocol
import app.focuspinetime.core.STEP_COLORS
import app.focuspinetime.core.Settings
import app.focuspinetime.core.Step

private const val MAX_EDITABLE_MINUTES = 60

@Composable
fun StepsTab(settings: Settings, change: ((Settings) -> Settings) -> Unit) {
    var editing by rememberSaveable { mutableStateOf<Int?>(null) }
    val steps = settings.steps
    val locale = locale()

    Text(stringResource(R.string.steps_help))
    steps.forEachIndexed { index, step ->
        Card(onClick = { editing = index }) {
            LabeledRow(Modifier.padding(12.dp), text = {
                Text(Icons[step.icon].label(locale.language), style = MaterialTheme.typography.titleMedium)
                val days = step.weekdays.sorted().joinToString(" ") { weekdayName(it, locale) }
                Text(listOf(stringResource(R.string.minutes, step.minutes), days).filter { it.isNotEmpty() }.joinToString(" · "))
            }) { Picture(step.icon, stepColor(step.color), 56.dp) }
        }
    }
    Text(stringResource(R.string.steps_total, steps.sumOf { it.minutes }))
    if (steps.size < Protocol.MAX_STEPS) {
        Button(onClick = {
            change { it.copy(steps = it.steps + Step("other", color = it.steps.size % STEP_COLORS.size)) }
            editing = steps.size
        }) { Text(stringResource(R.string.add_step)) }
    }

    val index = editing
    if (index != null && index in steps.indices) {
        StepDialog(
            step = steps[index],
            onChange = { new -> change { s -> s.copy(steps = s.steps.mapIndexed { i, old -> if (i == index) new else old }) } },
            onMove = { by ->
                val to = index + by
                if (to in steps.indices) {
                    change { s -> s.copy(steps = s.steps.toMutableList().apply { add(to, removeAt(index)) }) }
                    editing = to
                }
            },
            canMoveUp = index > 0, canMoveDown = index < steps.lastIndex,
            onDelete = {
                editing = null
                change { s -> s.copy(steps = s.steps.filterIndexed { i, _ -> i != index }) }
            },
            onClose = { editing = null },
        )
    }
}

@Composable
private fun StepDialog(
    step: Step, onChange: (Step) -> Unit, onMove: (Int) -> Unit, canMoveUp: Boolean, canMoveDown: Boolean,
    onDelete: () -> Unit, onClose: () -> Unit,
) {
    val language = locale().language
    AlertDialog(
        onDismissRequest = onClose,
        confirmButton = { Button(onClick = onClose) { Text(stringResource(R.string.done)) } },
        dismissButton = { TextButton(onClick = onDelete) { Text(stringResource(R.string.delete)) } },
        title = {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                Picture(step.icon, stepColor(step.color), 56.dp)
                Text(Icons[step.icon].label(language))
            }
        },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Stepper(stringResource(R.string.length), stringResource(R.string.minutes, step.minutes), step.minutes, 1..MAX_EDITABLE_MINUTES) {
                    onChange(step.copy(minutes = it))
                }
                Stepper(stringResource(R.string.reminders), step.reminders.toString(), step.reminders, 0..Protocol.MAX_REMINDERS) {
                    onChange(step.copy(reminders = it))
                }
                Text(stringResource(R.string.only_on))
                WeekdayChips(step.weekdays) { onChange(step.copy(weekdays = it)) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(onClick = { onMove(-1) }, enabled = canMoveUp) { Text(stringResource(R.string.move_up)) }
                    OutlinedButton(onClick = { onMove(1) }, enabled = canMoveDown) { Text(stringResource(R.string.move_down)) }
                }
                Text(stringResource(R.string.color))
                FlowRow {
                    for (i in STEP_COLORS.indices) {
                        Choice(i == step.color, stringResource(R.string.color_number, i + 1), { onChange(step.copy(color = i)) }) {
                            Picture(step.icon, stepColor(i), 40.dp)
                        }
                    }
                }
                Text(stringResource(R.string.picture))
                FlowRow {
                    for (icon in Icons.steps) {
                        Choice(icon.key == step.icon, icon.label(language), { onChange(step.copy(icon = icon.key)) }) {
                            Picture(icon.key, stepColor(step.color), 48.dp)
                        }
                    }
                }
            }
        },
    )
}

@Composable
private fun Choice(chosen: Boolean, name: String, onClick: () -> Unit, content: @Composable () -> Unit) {
    val ring = if (chosen) MaterialTheme.colorScheme.primary else Color.Transparent
    Box(
        Modifier.border(3.dp, ring, CircleShape).clickable(role = Role.RadioButton, onClick = onClick)
            .semantics { contentDescription = name; selected = chosen }.padding(5.dp),
    ) { content() }
}

@Composable
private fun Stepper(title: String, shown: String, value: Int, range: IntRange, onChange: (Int) -> Unit) {
    val less = stringResource(R.string.less)
    val more = stringResource(R.string.more)
    Column {
        Text(title)
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            OutlinedButton(
                onClick = { onChange(value - 1) }, enabled = value > range.first,
                modifier = Modifier.semantics { contentDescription = less },
            ) { Text("−") }
            Text(shown, style = MaterialTheme.typography.titleMedium)
            OutlinedButton(
                onClick = { onChange(value + 1) }, enabled = value < range.last,
                modifier = Modifier.semantics { contentDescription = more },
            ) { Text("+") }
        }
    }
}
