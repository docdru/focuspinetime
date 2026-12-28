package app.focuspinetime

import android.app.Application
import androidx.work.Constraints
import androidx.work.CoroutineWorker
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.WorkerParameters
import java.util.concurrent.TimeUnit

class App : Application() {
    lateinit var store: Store
        private set
    lateinit var sync: Sync
        private set

    override fun onCreate() {
        super.onCreate()
        store = Store(filesDir.resolve("state.json"))
        sync = Sync(this, store)
        // The watch gets 14 days at a time and loses a few seconds a day, so it needs the phone now and then
        WorkManager.getInstance(this).enqueueUniquePeriodicWork(
            "sync", ExistingPeriodicWorkPolicy.KEEP,
            PeriodicWorkRequestBuilder<SyncWorker>(6, TimeUnit.HOURS)
                .setConstraints(Constraints.Builder().setRequiresBatteryNotLow(true).build())
                .build(),
        )
    }
}

/** Out of reach is normal here (child at school); the next run tries again. */
class SyncWorker(context: android.content.Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result {
        (applicationContext as App).sync.send(quiet = true)
        return Result.success()
    }
}
