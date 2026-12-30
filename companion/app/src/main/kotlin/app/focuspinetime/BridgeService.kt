package app.focuspinetime

import android.app.ForegroundServiceStartNotAllowedException
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import android.util.Log
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch

/** Keeps the app alive in the background while [Bridge] works. Android wants a notification for that. */
class BridgeService : Service() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)
    private var running = false

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val app = application as App
        try {
            startForeground(NOTIFICATION, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        } catch (e: RuntimeException) { // not allowed now, or the permission was taken away
            Log.w(TAG, "Can't run in the background: ${e.javaClass.simpleName}")
            stopSelf()
            return START_NOT_STICKY
        }
        if (!app.store.state.value.complete) {
            stopSelf()
            return START_NOT_STICKY
        }
        if (!running) {
            running = true
            scope.launch { app.bridge.run() }
            scope.launch { app.store.state.collect { if (!it.complete) stopSelf() } }
        }
        app.bridge.nudge()
        return START_STICKY
    }

    override fun onDestroy() {
        scope.cancel()
    }

    private fun notification(): Notification {
        getSystemService(NotificationManager::class.java).createNotificationChannel(
            NotificationChannel(CHANNEL, getString(R.string.notification_channel), NotificationManager.IMPORTANCE_MIN),
        )
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.launcher_foreground)
            .setContentTitle(getString(R.string.notification))
            .setContentIntent(open)
            .setOngoing(true)
            .build()
    }

    companion object {
        private const val TAG = "BridgeService"
        private const val CHANNEL = "bridge"
        private const val NOTIFICATION = 1

        /** Safe to call at any time: does nothing before the server and the watch are known. */
        fun start(context: Context) {
            val app = context.applicationContext as App
            if (!app.store.state.value.complete || !app.bridge.allowed()) return
            try {
                context.startForegroundService(Intent(context, BridgeService::class.java))
            } catch (e: ForegroundServiceStartNotAllowedException) {
                // From the background only with the battery exception; the app's screen asks for it
                Log.w(TAG, "Android doesn't allow the start now")
            }
        }
    }
}

/** After the phone was restarted or the app was updated. */
class StartReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action in setOf(Intent.ACTION_BOOT_COMPLETED, Intent.ACTION_MY_PACKAGE_REPLACED)) {
            BridgeService.start(context)
        }
    }
}
