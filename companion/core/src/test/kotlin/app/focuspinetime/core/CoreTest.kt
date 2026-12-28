package app.focuspinetime.core

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.LocalDate
import java.time.LocalDateTime

class CoreTest {
    private fun resource(name: String) = checkNotNull(javaClass.getResourceAsStream("/vectors/$name")).readBytes()

    private fun checkVector(name: String) {
        val json = Json.parseToJsonElement(resource("$name.json").decodeToString()).jsonObject
        val entries = json.getValue("entries").jsonArray.map { it.jsonObject }.map { e ->
            val (h, m) = e.getValue("start").jsonPrimitive.content.split(":").map(String::toInt)
            Entry(LocalDate.parse(e.getValue("date").jsonPrimitive.content), h * 60 + m, e.getValue("steps").jsonArray.map {
                val s = it.jsonObject
                fun number(key: String) = s[key]?.jsonPrimitive?.int ?: 0
                Step(s.getValue("icon").jsonPrimitive.content, number("minutes"), number("reminders"), number("color"))
            })
        }
        assertArrayEquals(resource("$name.bin"), Protocol.encodePlan(entries, json.getValue("planId").jsonPrimitive.int))
    }

    @Test fun `encodes the shared test vectors`() {
        checkVector("school-morning")
        checkVector("empty")
    }

    private val monday = LocalDate.of(2027, 1, 11)

    @Test fun `routine ends at leave time`() {
        val e = Planner.day(monday, Settings()).entry!!
        assertEquals("07:05", e.start.hhmm())
        assertEquals("07:50", e.leave.hhmm())
    }

    @Test fun `days off`() {
        val s = Settings(skipped = setOf("2027-01-12"), holidays = listOf(DateRange("2027-01-13", "2027-01-14")))
        val off = Planner.days(monday, s).map { it.off }
        assertEquals(listOf(null, DayOff.SKIPPED, DayOff.HOLIDAY, DayOff.HOLIDAY, null, DayOff.WEEKDAY, DayOff.WEEKDAY), off.take(7))
        assertEquals(DayOff.TOO_LONG, Planner.day(monday, Settings(week = mapOf(1 to DaySchedule(leave = 30)))).off)
        assertEquals(DayOff.NO_STEPS, Planner.day(monday, Settings(steps = emptyList())).off)
    }

    @Test fun `public holidays`() {
        for (d in listOf("2027-01-01", "2027-03-26", "2027-03-29", "2027-05-06", "2027-05-17", "2028-04-14")) {
            assertTrue(d, Planner.isPublicHoliday(LocalDate.parse(d)))
        }
        assertTrue(!Planner.isPublicHoliday(monday))
    }

    @Test fun `steps for some weekdays only`() {
        val s = Settings(steps = defaultSteps() + Step("swim", 4, weekdays = setOf(3)))
        assertEquals(6, Planner.day(monday, s).entry!!.steps.size)
        assertEquals(7, Planner.day(monday.plusDays(2), s).entry!!.steps.size)
    }

    @Test fun `biggest plan fits on the watch`() {
        val s = Settings(
            week = (1..7).associateWith { DaySchedule(leave = 23 * 60) }, publicHolidays = false,
            steps = List(Protocol.MAX_STEPS) { Step("teeth", minutes = 5) },
        )
        assertTrue(Protocol.encodePlan(Planner.entries(monday, s)).size <= 1024)
    }

    @Test fun `transfer has no gaps`() {
        val plan = resource("school-morning.bin")
        val writes = Protocol.transfer(plan, 20)
        assertArrayEquals(byteArrayOf(1, plan.size.toByte(), 0), writes.first())
        assertArrayEquals(byteArrayOf(3), writes.last())
        val data = writes.drop(1).dropLast(1)
        assertTrue(data.all { it.size <= 20 })
        assertEquals(plan.toList(), data.flatMap { it.drop(3) })
        assertEquals(17, data[1][1].toInt())
    }

    @Test fun `plan id follows the content`() {
        val a = Planner.entries(monday, Settings())
        assertEquals(Protocol.planId(a), Protocol.planId(Planner.entries(monday, Settings())))
        assertNotEquals(Protocol.planId(a), Protocol.planId(Planner.entries(monday, Settings(steps = defaultSteps().drop(1)))))
    }

    @Test fun `reads status and results`() {
        assertEquals(WatchStatus(1, 3, 0x12345678, 2), Protocol.decodeStatus(byteArrayOf(1, 3, 0x78, 0x56, 0x34, 0x12, 2)))
        val day = monday.toEpochDay().toInt()
        val star = byteArrayOf(day.toByte(), (day shr 8).toByte(), 0xA9.toByte(), 1, 6, 3, 0x3F, 0, 0xCC.toByte(), 1)
        val open = byteArrayOf((day + 1).toByte(), (day shr 8).toByte(), 0xA9.toByte(), 1, 6, 0, 3, 0, -1, -1)
        val results = Protocol.decodeResults(star + open)
        assertEquals(Result("2027-01-11", 425, 6, 6, true, 460), results[0])
        assertEquals(Result("2027-01-12", 425, 6, 2, false, null), results[1])
        assertEquals(results, mergeResults(results, results.take(1)))
    }

    @Test fun `current time`() {
        assertArrayEquals(
            byteArrayOf(0xEB.toByte(), 7, 1, 11, 7, 5, 9, 1, 0x80.toByte(), 0),
            Protocol.currentTime(LocalDateTime.of(2027, 1, 11, 7, 5, 9, 500_000_000)),
        )
    }

    @Test fun `every picture has a name`() {
        assertEquals(36, Icons.steps.size)
        assertTrue(Icons.steps.all { it.en.isNotBlank() && it.de.isNotBlank() })
        assertTrue(defaultSteps().all { Icons[it.icon].key == it.icon })
    }
}
