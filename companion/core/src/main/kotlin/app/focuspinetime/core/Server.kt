package app.focuspinetime.core

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URI
import java.net.URLEncoder
import java.util.Base64

class ServerException(val reason: Reason) : Exception(reason.name) {
    enum class Reason {
        BAD_ADDRESS,

        /** No network, or nothing answers there. */
        OFFLINE,

        /** Something answers, but not the MorningRoutine server. */
        NOT_THE_SERVER,
        WRONG_CODE,
        TOO_MANY_TRIES,

        /** The access was removed on the admin page. */
        REMOVED,
        FAILED,
    }
}

@Serializable
private data class PairRequest(val code: String, val name: String, @SerialName("app_version") val appVersion: String)

@Serializable
data class Paired(val token: String, val child: String)

@Serializable
private data class WatchReport(@SerialName("plan_id") val planId: Long, val results: String)

/** What the watch should have. */
@Serializable
data class Wanted(
    val child: String,
    @SerialName("plan_id") val planId: Long,
    private val plan: String,
    val stars: Int,
    val streak: Int,
    /** For [Server.wait]. */
    val revision: String,
) {
    val planBytes: ByteArray get() = Base64.getDecoder().decode(plan)
}

@Serializable
private data class Revision(val revision: String)

/**
 * The MorningRoutine server (docdru/MorningRoutine, server/src/morningserver/routes/device.py). The calls block.
 * @param address as from [normalized]
 */
class Server(private val address: String, private val token: String = "") {

    fun pair(code: String, deviceName: String, appVersion: String): Paired =
        call("POST", "/pair", json.encodeToString(PairRequest(code, deviceName.take(60), appVersion.take(20))))

    /** Gives the access back. */
    fun unpair() {
        request("DELETE", "/pair", null, SHORT)
    }

    fun sync(planId: Long, results: ByteArray): Wanted =
        call("POST", "/watch", json.encodeToString(WatchReport(planId, Base64.getEncoder().encodeToString(results))))

    /** Returns when something changed since [revision], or after about 50 seconds. */
    fun wait(revision: String): String =
        call<Revision>("GET", "/wait?revision=" + URLEncoder.encode(revision, "UTF-8"), null, LONG).revision

    private inline fun <reified T> call(method: String, path: String, body: String?, timeout: Int = SHORT): T {
        val answer = request(method, path, body, timeout)
        return try {
            json.decodeFromString<T>(answer)
        } catch (e: IllegalArgumentException) { // also what the JSON library throws
            throw ServerException(ServerException.Reason.NOT_THE_SERVER)
        }
    }

    private fun request(method: String, path: String, body: String?, timeout: Int): String {
        val http = URI("$address/api/device$path").toURL().openConnection() as HttpURLConnection
        try {
            http.requestMethod = method
            http.connectTimeout = SHORT
            http.readTimeout = timeout
            http.instanceFollowRedirects = false // the token goes to this address only
            http.useCaches = false
            http.setRequestProperty("Accept", "application/json")
            if (token.isNotEmpty()) http.setRequestProperty("Authorization", "Bearer $token")
            if (body != null) {
                http.doOutput = true
                http.setRequestProperty("Content-Type", "application/json")
                http.outputStream.use { it.write(body.encodeToByteArray()) }
            }
            val status = http.responseCode
            val answer = (if (status < 400) http.inputStream else http.errorStream)?.use { it.limited() }.orEmpty()
            if (status in 200..299) return answer
            throw ServerException(reason(status, answer))
        } catch (e: IOException) {
            throw ServerException(ServerException.Reason.OFFLINE)
        } finally {
            http.disconnect()
        }
    }

    private fun reason(status: Int, answer: String) = when {
        "\"wrong_code\"" in answer -> ServerException.Reason.WRONG_CODE
        "\"device_unknown\"" in answer -> ServerException.Reason.REMOVED
        status == 429 -> ServerException.Reason.TOO_MANY_TRIES
        status in 502..504 -> ServerException.Reason.OFFLINE // the proxy is there, the server isn't
        "\"reason\"" in answer -> ServerException.Reason.FAILED
        else -> ServerException.Reason.NOT_THE_SERVER
    }

    private fun InputStream.limited(): String {
        val bytes = readNBytes(MAX_ANSWER + 1)
        if (bytes.size > MAX_ANSWER) throw ServerException(ServerException.Reason.NOT_THE_SERVER)
        return bytes.decodeToString()
    }

    companion object {
        private const val SHORT = 15_000
        private const val LONG = 70_000
        private const val MAX_ANSWER = 100_000
        private val json = Json { ignoreUnknownKeys = true }

        /** What a parent types, as "https://host[:port]", without a path. Only https. */
        fun normalized(typed: String): String {
            val text = typed.trim()
            val uri = runCatching { URI(if ("://" in text) text else "https://$text") }.getOrNull()
            val host = uri?.host
            if (host.isNullOrEmpty() || uri.scheme.lowercase() != "https" || uri.userInfo != null) {
                throw ServerException(ServerException.Reason.BAD_ADDRESS)
            }
            return "https://${host.lowercase()}" + if (uri.port > 0) ":${uri.port}" else ""
        }
    }
}
