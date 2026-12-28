package app.focuspinetime

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import app.focuspinetime.ui.MainScreen

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        val app = application as App
        setContent { MainScreen(app.store, app.bridge) }
    }

    override fun onStart() {
        super.onStart()
        BridgeService.start(this)
    }
}
