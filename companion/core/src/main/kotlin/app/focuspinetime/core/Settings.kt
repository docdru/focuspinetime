package app.focuspinetime.core

import kotlinx.serialization.Serializable

/** Times are minutes after midnight, dates are ISO strings (yyyy-MM-dd), weekdays are ISO numbers (1 = Monday). */
@Serializable
data class DaySchedule(val enabled: Boolean = true, val leave: Int = 7 * 60 + 50)

@Serializable
data class Step(
    /** Key in protocol/icons.json. */
    val icon: String,
    val minutes: Int = 5,
    /** Extra vibrations during the step, closer together towards its end. */
    val reminders: Int = 0,
    /** Index into [STEP_COLORS]. */
    val color: Int = 0,
    /** Empty = every routine day. */
    val weekdays: Set<Int> = emptySet(),
)

@Serializable
data class DateRange(val from: String, val to: String)

@Serializable
data class Settings(
    val week: Map<Int, DaySchedule> = (1..7).associateWith { DaySchedule(enabled = it <= 5) },
    val steps: List<Step> = defaultSteps(),
    /** Single days without a routine. */
    val skipped: Set<String> = emptySet(),
    val holidays: List<DateRange> = emptyList(),
    /** Public holidays of the canton of Zurich, as in MorningRoutine. */
    val publicHolidays: Boolean = true,
)

fun defaultSteps(): List<Step> = listOf(
    Step("dressed", minutes = 10, reminders = 1, color = 0),
    Step("breakfast", minutes = 17, reminders = 2, color = 1),
    Step("teeth", minutes = 6, reminders = 1, color = 2),
    Step("snack", minutes = 5, color = 3),
    Step("shoes", minutes = 5, reminders = 1, color = 4),
    Step("door", minutes = 2, color = 5),
)

/** RGB. The order is part of the protocol. */
val STEP_COLORS = listOf(0xB79CF0, 0xF59A4A, 0x6DB3F2, 0x8BD16A, 0x4CC9B0, 0xF2766B, 0xF48FB1, 0xF5C542)

fun Int.hhmm(): String = "%02d:%02d".format(this / 60, this % 60)
