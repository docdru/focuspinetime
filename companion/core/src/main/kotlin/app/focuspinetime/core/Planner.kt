package app.focuspinetime.core

import java.time.LocalDate

/** One routine on one day, as the watch plays it. */
data class Entry(val date: LocalDate, val start: Int, val steps: List<Step>) {
    val leave: Int get() = start + steps.sumOf { it.minutes }
}

enum class DayOff { WEEKDAY, SKIPPED, HOLIDAY, PUBLIC_HOLIDAY, NO_STEPS, TOO_LONG }

data class Day(val date: LocalDate, val entry: Entry?, val off: DayOff?)

/** Turns weekdays, holidays and steps into finished days. Order of the rules as in MorningRoutine. */
object Planner {
    /** Today and the 13 days after it. */
    const val DAYS = 14

    fun day(date: LocalDate, s: Settings): Day {
        fun off(reason: DayOff) = Day(date, null, reason)
        val iso = date.toString()
        val weekday = date.dayOfWeek.value
        val schedule = s.week[weekday] ?: DaySchedule(enabled = false)
        if (iso in s.skipped) return off(DayOff.SKIPPED)
        if (!schedule.enabled) return off(DayOff.WEEKDAY)
        if (s.publicHolidays && isPublicHoliday(date)) return off(DayOff.PUBLIC_HOLIDAY)
        if (s.holidays.any { iso >= it.from && iso <= it.to }) return off(DayOff.HOLIDAY)
        val steps = s.steps.filter { it.weekdays.isEmpty() || weekday in it.weekdays }.take(Protocol.MAX_STEPS)
        if (steps.isEmpty()) return off(DayOff.NO_STEPS)
        val start = schedule.leave - steps.sumOf { it.minutes }
        if (start < 0) return off(DayOff.TOO_LONG)
        return Day(date, Entry(date, start, steps), null)
    }

    fun days(today: LocalDate, s: Settings): List<Day> = (0L until DAYS).map { day(today.plusDays(it), s) }

    /** The days that go to the watch. */
    fun entries(today: LocalDate, s: Settings): List<Entry> = days(today, s).mapNotNull { it.entry }

    fun isPublicHoliday(date: LocalDate): Boolean {
        val easter = easterSunday(date.year)
        return (date.monthValue to date.dayOfMonth) in FIXED_HOLIDAYS || date in EASTER_OFFSETS.map { easter.plusDays(it) }
    }

    private val FIXED_HOLIDAYS = setOf(1 to 1, 1 to 2, 5 to 1, 8 to 1, 12 to 25, 12 to 26)

    /** Good Friday, Easter Monday, Ascension, Whit Monday. */
    private val EASTER_OFFSETS = listOf(-2L, 1L, 39L, 50L)

    /** Anonymous Gregorian algorithm (Meeus/Jones/Butcher). */
    private fun easterSunday(year: Int): LocalDate {
        val a = year % 19
        val b = year / 100
        val c = year % 100
        val h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30
        val l = (32 + 2 * (b % 4) + 2 * (c / 4) - h - c % 4) % 7
        val m = (a + 11 * h + 22 * l) / 451
        val n = h + l - 7 * m + 114
        return LocalDate.of(year, n / 31, n % 31 + 1)
    }
}
