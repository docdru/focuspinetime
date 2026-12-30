package app.focuspinetime

import android.util.AtomicFile
import android.util.Log
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.io.File

@Serializable
data class ServerAccess(val address: String, val token: String) {
    override fun toString() = "ServerAccess" // never in a log
}

@Serializable
data class State(
    val server: ServerAccess? = null,
    val child: String = "",
    /** Bluetooth address, null = no watch yet. */
    val watch: String? = null,
    /** When the watch last had everything from the server, in milliseconds since 1970. */
    val upToDateAt: Long? = null,
) {
    val complete get() = server != null && watch != null
}

/** Everything the app remembers, in one private file that is not part of backups. */
class Store(file: File) {
    private val file = AtomicFile(file)
    private val json = Json { ignoreUnknownKeys = true }
    private val current = MutableStateFlow(load())
    val state: StateFlow<State> = current

    @Synchronized
    fun update(change: (State) -> State) {
        val new = change(current.value)
        if (new == current.value) return
        current.value = new
        val out = file.startWrite()
        try {
            out.write(json.encodeToString(new).encodeToByteArray())
            file.finishWrite(out)
        } catch (e: java.io.IOException) {
            file.failWrite(out)
            Log.e("Store", "Can't save", e)
        }
    }

    private fun load(): State {
        if (!file.baseFile.exists()) return State()
        return try {
            json.decodeFromString<State>(file.readFully().decodeToString())
        } catch (e: Exception) {
            Log.e("Store", "Can't read the file, starting over: ${e.javaClass.simpleName}")
            State()
        }
    }
}
