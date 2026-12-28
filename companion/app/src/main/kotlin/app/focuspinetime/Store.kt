package app.focuspinetime

import android.util.AtomicFile
import android.util.Log
import app.focuspinetime.core.Result
import app.focuspinetime.core.Settings
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.io.File

@Serializable
data class State(
    val settings: Settings = Settings(),
    /** Bluetooth address, null = no watch yet. */
    val watch: String? = null,
    /** The plan the watch has. */
    val sentPlanId: Int? = null,
    /** Milliseconds since 1970. */
    val lastContact: Long? = null,
    val results: List<Result> = emptyList(),
)

/** Everything the app remembers, in one private file. */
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
            Log.e("Store", "Can't read the settings, starting over", e)
            State()
        }
    }
}
