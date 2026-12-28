package app.focuspinetime

import android.app.Application
import android.content.Context
import androidx.work.CoroutineWorker
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import java.util.concurrent.TimeUnit

class App : Application() {
    lateinit var store: Store
        private set
    lateinit var bridge: Bridge
        private set

    override fun onCreate() {
        super.onCreate()
        store = Store(filesDir.resolve("state.json"))
        bridge = Bridge(this, store)
        // In case Android stopped the service, and to try again soon after a long time without the server
        WorkManager.getInstance(this).enqueueUniquePeriodicWork(
            "sync", ExistingPeriodicWorkPolicy.UPDATE,
            PeriodicWorkRequestBuilder<StartWorker>(30, TimeUnit.MINUTES).build(),
        )
    }
}

class StartWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result {
        BridgeService.start(applicationContext)
        return Result.success()
    }
}
