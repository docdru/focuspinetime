package app.focuspinetime.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import app.focuspinetime.R
import app.focuspinetime.Store
import app.focuspinetime.Sync
import app.focuspinetime.core.Settings

private enum class Tab(@param:StringRes val title: Int, val picture: String) {
    WATCH(R.string.tab_watch, "ui_star"), STEPS(R.string.tab_steps, "dressed"), DAYS(R.string.tab_days, "door")
}

@Composable
fun MainScreen(store: Store, sync: Sync) {
    var tab by rememberSaveable { mutableStateOf(Tab.WATCH) }
    val state by store.state.collectAsStateWithLifecycle()
    val change = { edit: (Settings) -> Settings -> store.update { it.copy(settings = edit(it.settings)) } }
    Scaffold(bottomBar = {
        NavigationBar {
            for (t in Tab.entries) {
                NavigationBarItem(
                    selected = t == tab, onClick = { tab = t },
                    icon = { Picture(t.picture, stepColor(if (t == tab) 7 else 0), 32.dp) },
                    label = { Text(stringResource(t.title)) },
                )
            }
        }
    }) { inner ->
        key(tab) {
            Column(
                Modifier.fillMaxSize().padding(inner).imePadding().verticalScroll(rememberScrollState()).padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                when (tab) {
                    Tab.WATCH -> WatchTab(state, sync, change)
                    Tab.STEPS -> StepsTab(state.settings, change)
                    Tab.DAYS -> DaysTab(state.settings, change)
                }
            }
        }
    }
}
