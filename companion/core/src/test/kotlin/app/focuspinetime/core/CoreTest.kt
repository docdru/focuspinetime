package app.focuspinetime.core

import com.sun.net.httpserver.HttpServer
import kotlinx.coroutines.runBlocking
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.net.InetSocketAddress
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.LocalDateTime
import java.util.Base64

/** The watch's side of the protocol, as firmware/src/components/ble/RoutineService.cpp has it. */
private class FakeWatch(
    override val maxWrite: Int = 244,
    var plan: ByteArray = vector("empty"),
    var stars: Int = 0,
    var streak: Int = 0,
) : WatchLink {
    var time: ByteArray? = null
    var writes = 0
    var results = ByteArray(0)
    var onStatus: (Int) -> Unit = {}
    private var reads = 0
    private var expected = 0
    private var received = ByteArray(0)

    override suspend fun status(): ByteArray {
        onStatus(++reads)
        return ByteBuffer.allocate(13).order(ByteOrder.LITTLE_ENDIAN).put(3).put(plan[3]).put(plan, 4, 4)
            .put((results.size / 10).toByte()).putShort(stars.toShort()).putShort(streak.toShort()).putShort(9).array()
    }

    override suspend fun results() = results

    /** The running routine: date, wake time and what is done. */
    var date = 0
    var done = 0L
    var kind: Byte = 0

    override suspend fun progress(): ByteArray = ByteBuffer.allocate(10).order(ByteOrder.LITTLE_ENDIAN)
        .putShort(date.toShort()).putShort(420).putInt(done.toInt()).put(-1).put(kind).array()

    override suspend fun time(bytes: ByteArray) {
        time = bytes
    }

    override suspend fun command(bytes: ByteArray) {
        assertTrue(bytes.size <= maxWrite)
        writes++
        val value = if (bytes.size > 2) (bytes[1].toInt() and 0xFF) or ((bytes[2].toInt() and 0xFF) shl 8) else 0
        when (bytes[0].toInt()) {
            1 -> { expected = value; received = ByteArray(0) }
            2 -> { assertEquals(received.size, value); received += bytes.copyOfRange(3, bytes.size) }
            3 -> { assertEquals(expected, received.size); plan = received }
            5 -> {
                assertEquals(9, bytes.size)
                assertEquals(listOf(date, 420), ByteBuffer.wrap(bytes, 1, 4).order(ByteOrder.LITTLE_ENDIAN).let { listOf(it.short.toInt(), it.short.toInt()) })
                done = done or ByteBuffer.wrap(bytes, 5, 4).order(ByteOrder.LITTLE_ENDIAN).int.toLong()
            }
            4 -> { stars = value; if (bytes[3].toInt() == 1) streak = 0 }
        }
    }
}

private fun vector(name: String): ByteArray =
    CoreTest::class.java.getResourceAsStream("/vectors/$name.bin")!!.use { it.readBytes() }

private fun id(plan: ByteArray) = ByteBuffer.wrap(plan, 4, 4).order(ByteOrder.LITTLE_ENDIAN).int.toLong() and 0xFFFFFFFFL

private fun wanted(plan: ByteArray, stars: Int = 0, streak: Int = 0) =
    Wanted("Alice", id(plan), Base64.getEncoder().encodeToString(plan), stars, streak, "r1")

class CoreTest {
    private val now = LocalDateTime.of(2027, 1, 11, 7, 5, 30)
    private val school = vector("school-morning")

    // ---- Exchange ----------------------------------------------------------------------------

    @Test fun planAndStarsGoToTheWatchAndTheServerHearsOfIt() {
        for (maxWrite in listOf(20, 244)) {
            val watch = FakeWatch(maxWrite, streak = 2)
            watch.results = ByteArray(20) { it.toByte() }
            val reported = mutableListOf<Long>()
            val end = runBlocking {
                Exchange.run(watch, now) { planId, results ->
                    assertArrayEquals(watch.results, results)
                    reported += planId
                    wanted(school, stars = 7)
                }
            }
            assertArrayEquals(school, watch.plan)
            assertEquals(listOf(7, 0), listOf(watch.stars, watch.streak))
            assertEquals(listOf(id(vector("empty")), id(school)), reported)
            assertEquals("r1", end.revision)
            assertArrayEquals(byteArrayOf(0xEB.toByte(), 7, 1, 11, 7, 5, 30, 1, 0, 0), watch.time)
        }
    }

    @Test fun nothingIsWrittenWhenNothingChanged() {
        val watch = FakeWatch(plan = school, stars = 3, streak = 1)
        runBlocking { Exchange.run(watch, now) { _, _ -> wanted(school, stars = 3, streak = 1) } }
        assertEquals(0, watch.writes)
    }

    @Test fun aStarEarnedMeanwhileIsNotLost() {
        val watch = FakeWatch(plan = school, stars = 3, streak = 1)
        // Reads: 1 firmware, 2 before asking the server, 3 before writing the stars
        watch.onStatus = { if (it == 3) { watch.stars++; watch.streak++; watch.results = ByteArray(10) } }
        runBlocking {
            Exchange.run(watch, now) { _, results -> wanted(school, stars = if (results.isEmpty()) 5 else 6, streak = 2) }
        }
        assertEquals(6, watch.stars)
        assertEquals(2, watch.streak)
    }

    @Test fun aWatchThatForgetsDoesNotLoopForever() {
        val forgetful = object : WatchLink by FakeWatch() {
            override suspend fun command(bytes: ByteArray) = Unit
        }
        assertThrows(NotKeptException::class.java) { runBlocking { Exchange.run(forgetful, now) { _, _ -> wanted(school) } } }
    }

    @Test fun withoutTheServerTheWatchStillGetsTheTime() {
        val watch = FakeWatch()
        assertThrows(ServerException::class.java) {
            runBlocking { Exchange.run(watch, now) { _, _ -> throw ServerException(ServerException.Reason.OFFLINE) } }
        }
        assertEquals(10, watch.time?.size)
    }

    @Test fun otherFirmwareIsLeftAlone() {
        assertNull(Protocol.decodeStatus(byteArrayOf(1, 0, 0, 0, 0, 0, 0)))
        val other = object : WatchLink by FakeWatch() {
            override suspend fun status() = ByteArray(13) { 1 }
            override suspend fun time(bytes: ByteArray) = error("must not be written")
        }
        assertThrows(WrongFirmwareException::class.java) { runBlocking { Exchange.run(other, now) { _, _ -> wanted(school) } } }
    }

    @Test fun tapsAddUp() {
        val watch = FakeWatch(plan = school).apply { date = 20829; done = 0b001 }
        val reports = mutableListOf<Long>()
        val taps = runBlocking {
            Exchange.shareTaps(watch) { p ->
                assertEquals(Progress(20829, 420, p.done, 0xFF, false), p)
                reports += p.done
                Tapped(p.done or 0x1010, "t")
            }
        }
        assertEquals("t", taps)
        assertEquals(0x1011L, watch.done)
        assertEquals(listOf(1L, 0x1011L), reports)
        // The evening is not the server's business
        watch.kind = 2
        runBlocking { Exchange.shareTaps(watch) { p -> assertEquals(Progress(0, 0, 0, 0xFF, false), p); Tapped(0, "t") } }
        watch.kind = 0
        // No routine runs: nothing to write
        watch.date = 0
        watch.done = 0
        val before = watch.writes
        runBlocking { Exchange.shareTaps(watch) { Tapped(0x1010, "t") } }
        assertEquals(before, watch.writes)
    }

    // ---- Server ------------------------------------------------------------------------------

    private var http: HttpServer? = null
    private val seen = mutableListOf<String>()

    @After fun stop() {
        http?.stop(0)
    }

    private fun answering(status: Int, body: String, headers: Map<String, String> = emptyMap()): Server {
        http?.stop(0)
        http = HttpServer.create(InetSocketAddress("127.0.0.1", 0), 0).apply {
            createContext("/") { x ->
                seen += "${x.requestMethod} ${x.requestURI} ${x.requestHeaders.getFirst("Authorization")} " +
                    x.requestBody.readBytes().decodeToString()
                headers.forEach { (k, v) -> x.responseHeaders.add(k, v) }
                val bytes = body.encodeToByteArray()
                x.sendResponseHeaders(status, if (bytes.isEmpty()) -1 else bytes.size.toLong())
                x.responseBody.use { it.write(bytes) }
            }
            start()
        }
        return Server("http://127.0.0.1:${http!!.address.port}", "secret")
    }

    private fun failure(server: Server) =
        assertThrows(ServerException::class.java) { server.sync(1, ByteArray(0)) }.reason

    @Test fun requests() {
        val plan = Base64.getEncoder().encodeToString(school)
        val answer = """{"child":"Alice","plan_id":4294967295,"plan":"$plan","stars":3,"streak":1,"revision":"a.1","new":1}"""
        val got = answering(200, answer).sync(0xFFFFFFFFL, byteArrayOf(1, 2))
        assertEquals(4294967295L, got.planId)
        assertArrayEquals(school, got.planBytes)
        answering(200, """{"revision":"b","taps":"c"}""").wait(Known("2027-01-11.1 x", "t"))
        answering(200, """{"done":3,"taps":"c"}""").progress(7, Progress(20829, 420, 1, 0xFF, false))
        answering(200, """{"done":0,"taps":"c"}""").progress(0, null)
        answering(200, """{"token":"t","child":"Alice","untouched":true}""").pair("012345", "Phone", "1.0")
        answering(204, "").unpair()
        assertEquals(
            listOf(
                """POST /api/device/watch Bearer secret {"plan_id":4294967295,"results":"AQI="}""",
                "GET /api/device/wait?revision=2027-01-11.1+x&taps=t Bearer secret ",
                """POST /api/device/watch/progress Bearer secret {"plan_id":7,"connected":true,"date":20829,"done":1,"asking":255,"charging":false}""",
                """POST /api/device/watch/progress Bearer secret {"plan_id":0,"connected":false,"date":0,"done":0,"asking":255,"charging":false}""",
                """POST /api/device/pair Bearer secret {"code":"012345","name":"Phone","app_version":"1.0"}""",
                "DELETE /api/device/pair Bearer secret ",
            ),
            seen,
        )
    }

    @Test fun failures() {
        assertEquals(ServerException.Reason.REMOVED, failure(answering(401, """{"reason":"device_unknown","params":{}}""")))
        assertEquals(ServerException.Reason.WRONG_CODE, failure(answering(401, """{"reason":"wrong_code","params":{}}""")))
        assertEquals(ServerException.Reason.TOO_MANY_TRIES, failure(answering(429, "{}")))
        assertEquals(ServerException.Reason.FAILED, failure(answering(422, """{"reason":"bad_results","params":{}}""")))
        assertEquals(ServerException.Reason.OFFLINE, failure(answering(502, "<html>")))
        assertEquals(ServerException.Reason.NOT_THE_SERVER, failure(answering(200, "<html>hello</html>")))
        assertEquals(ServerException.Reason.NOT_THE_SERVER, failure(answering(404, "<html>")))
        assertEquals(ServerException.Reason.NOT_THE_SERVER, failure(answering(200, "x".repeat(200_000))))
        // A redirect is not followed, so the token stays with the address it is for.
        assertEquals(ServerException.Reason.NOT_THE_SERVER, failure(answering(302, "", mapOf("Location" to "http://127.0.0.1:1/"))))
        val gone = answering(200, "{}")
        http!!.stop(0)
        assertEquals(ServerException.Reason.OFFLINE, failure(gone))
    }

    @Test fun addresses() {
        assertEquals("https://morning.example.org", Server.normalized(" Morning.example.org/ "))
        assertEquals("https://morning.example.org:8443", Server.normalized("https://morning.example.org:8443/x?y"))
        for (bad in listOf("", "http://morning.example.org", "https://a:b@example.org", "two words", "https://")) {
            assertThrows(ServerException::class.java) { Server.normalized(bad) }
        }
    }

    /** Against a real server, only when asked for: TEST_SERVER=http://127.0.0.1:8099 TEST_CODE=123456 */
    @Test fun realServer() {
        val address = System.getenv("TEST_SERVER") ?: return
        val token = Server(address).pair(System.getenv("TEST_CODE"), "Test bridge", "1").token
        val server = Server(address, token)
        val watch = FakeWatch(stars = 5)
        val end = runBlocking { Exchange.run(watch, now) { id, results -> server.sync(id, results) } }
        assertEquals(id(watch.plan), end.planId)
        assertEquals(end.stars, watch.stars)
        assertTrue(watch.plan.size > 20)
        val taps = runBlocking { Exchange.shareTaps(watch) { server.progress(end.planId, it) } }
        assertEquals(Known(end.revision, taps), server.wait(Known("old", taps)))
        server.unpair()
        assertEquals(ServerException.Reason.REMOVED, failure(server))
    }
}
