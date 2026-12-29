package app.focuspinetime.core

import java.time.LocalDateTime

/** A connected watch. */
interface WatchLink {
    /** Longest write in bytes. */
    val maxWrite: Int
    suspend fun status(): ByteArray
    suspend fun results(): ByteArray
    suspend fun progress(): ByteArray
    suspend fun command(bytes: ByteArray)
    suspend fun time(bytes: ByteArray)
}

class WrongFirmwareException : Exception()

/** The watch accepts what it is sent, but doesn't have it afterwards. */
class NotKeptException : Exception()

object Exchange {
    /**
     * Brings the watch and the server together: the time and what the server wants to the watch,
     * the results to the server. Runs until the watch has everything, so the server also hears
     * that it does.
     * @param sync asks the server, see [Server.sync]
     */
    suspend fun run(
        watch: WatchLink,
        now: LocalDateTime,
        sync: suspend (planId: Long, results: ByteArray) -> Wanted,
    ): Wanted {
        status(watch) // the right firmware?
        watch.time(Protocol.currentTime(now)) // first, because it is useful without the server too
        repeat(ROUNDS) {
            val before = status(watch)
            val wanted = sync(before.planId, watch.results())
            val sameStars = before.stars == wanted.stars && !(before.streak > 0 && wanted.streak == 0)
            if (before.planId == wanted.planId && sameStars) return wanted

            if (before.planId != wanted.planId) {
                for (command in Protocol.transfer(wanted.planBytes, watch.maxWrite)) watch.command(command)
            }
            // A star that the child got since then is not in the server's number: another round.
            if (!sameStars && status(watch).stars == before.stars) {
                watch.command(Protocol.setStars(wanted.stars, endStreak = wanted.streak == 0))
            }
        }
        throw NotKeptException()
    }

    /**
     * Brings the taps of the watch and the tablet together.
     * @param report asks the server, see [Server.progress]
     * @return the server's token for what is tapped now
     */
    suspend fun shareTaps(watch: WatchLink, report: suspend (Progress) -> Tapped): String {
        repeat(ROUNDS) {
            var here = Protocol.decodeProgress(watch.progress()) ?: throw WrongFirmwareException()
            if (here.extra) here = Progress(0, 0, 0, 0xFF, here.charging) // the server only wants to know about the morning
            val all = report(here)
            if (here.date == 0 || all.done and here.done.inv() == 0L) return all.taps
            watch.command(Protocol.setDone(here, all.done))
        }
        throw NotKeptException()
    }

    suspend fun status(watch: WatchLink): WatchStatus =
        Protocol.decodeStatus(watch.status()) ?: throw WrongFirmwareException()

    private const val ROUNDS = 4
}
