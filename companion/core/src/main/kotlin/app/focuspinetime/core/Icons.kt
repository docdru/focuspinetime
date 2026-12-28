package app.focuspinetime.core

import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

@Serializable
data class StepIcon(val id: Int, val key: String, val en: String = "", val de: String = "", val ui: Boolean = false) {
    /** The character of this picture in kids-icons.ttf. */
    val glyph: String get() = (0xE000 + id).toChar().toString()

    fun label(language: String): String = if (language == "de") de else en
}

/** The pictures of protocol/icons.json. */
object Icons {
    @Serializable
    private data class IconFile(val icons: List<StepIcon>)

    private val json = Json { ignoreUnknownKeys = true }

    private val all: List<StepIcon> by lazy {
        val text = checkNotNull(Icons::class.java.getResourceAsStream("/icons.json")).use { it.reader().readText() }
        json.decodeFromString<IconFile>(text).icons
    }
    private val byKey by lazy { all.associateBy { it.key } }

    /** The pictures a parent can choose for a step. */
    val steps: List<StepIcon> by lazy { all.filter { !it.ui } }

    operator fun get(key: String): StepIcon = byKey[key] ?: byKey.getValue("other")
}
