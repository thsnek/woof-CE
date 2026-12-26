package dev.velqios.desktop

import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.os.Build
import dev.velqios.desktop.runtime.SessionManager

class VelqiApplication : Application() {
    override fun onCreate() {
        super.onCreate()
        createNotificationChannels()
        SessionManager.init(this)
    }

    private fun createNotificationChannels() {
        val nm = getSystemService(NotificationManager::class.java) ?: return
        val sessionChannel = NotificationChannel(
            CHANNEL_SESSION,
            getString(R.string.notif_channel_session),
            NotificationManager.IMPORTANCE_LOW
        ).apply {
            description = getString(R.string.notif_channel_session_desc)
            setShowBadge(false)
        }
        nm.createNotificationChannel(sessionChannel)
    }

    companion object {
        const val CHANNEL_SESSION = "velqi_desktop_session"
    }
}
