package app.focuspinetime.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.material3.Card
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import app.focuspinetime.core.Icons
import app.focuspinetime.core.STEP_COLORS
import java.time.DayOfWeek
import java.time.format.TextStyle as DateStyle
import java.util.Locale

@Composable
fun WatchTheme(content: @Composable () -> Unit) {
    val colors = if (isSystemInDarkTheme()) {
        darkColorScheme(primary = Color(0xFFF5C542), onPrimary = Color(0xFF2B2100), secondaryContainer = Color(0xFF4A3F1C))
    } else {
        lightColorScheme(primary = Color(0xFF6B5200), secondaryContainer = Color(0xFFFFE39A))
    }
    MaterialTheme(colorScheme = colors, content = content)
}

fun stepColor(index: Int): Color = Color(0xFF000000 or STEP_COLORS[index.mod(STEP_COLORS.size)].toLong())

@Composable
fun locale(): Locale = LocalConfiguration.current.locales[0]

fun weekdayName(day: Int, locale: Locale, style: DateStyle = DateStyle.SHORT): String =
    DayOfWeek.of(day).getDisplayName(style, locale)

/** A picture as on the watch: colored on black. Decorative; name the step in text or with a content description. */
@Composable
fun Picture(key: String, color: Color, size: Dp = 48.dp) {
    val assets = LocalContext.current.assets
    val family = remember(assets) { FontFamily(Font("kids-icons.ttf", assets)) }
    val fontSize = with(LocalDensity.current) { (size * 0.62f).toSp() }
    Box(
        Modifier.size(size).clip(CircleShape).background(Color.Black).clearAndSetSemantics {},
        contentAlignment = Alignment.Center,
    ) {
        BasicText(Icons[key].glyph, style = TextStyle(color = color, fontFamily = family, fontSize = fontSize, lineHeight = fontSize))
    }
}

@Composable
fun Section(title: String? = null, help: String? = null, content: @Composable ColumnScope.() -> Unit) {
    Card(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            if (title != null) Text(title, style = MaterialTheme.typography.titleMedium)
            if (help != null) Text(help, style = MaterialTheme.typography.bodyMedium)
            content()
        }
    }
}

@Composable
fun WeekdayChips(selected: Set<Int>, onChange: (Set<Int>) -> Unit) {
    val locale = locale()
    androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        for (day in 1..7) {
            FilterChip(
                selected = day in selected,
                onClick = { onChange(if (day in selected) selected - day else selected + day) },
                label = { Text(weekdayName(day, locale)) },
            )
        }
    }
}

@Composable
fun LabeledRow(modifier: Modifier = Modifier, text: @Composable ColumnScope.() -> Unit, end: @Composable () -> Unit) {
    Row(modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f), content = text)
        end()
    }
}
