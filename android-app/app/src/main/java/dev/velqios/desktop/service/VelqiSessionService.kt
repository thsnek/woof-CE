package dev.velqios.desktop.service

import android.app.Notification
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import dev.velqios.desktop.R
import dev.velqios.desktop.VelqiApplication
import dev.velqios.desktop.runtime.SessionManager
import dev.velqios.desktop.ui.desktop.DesktopActivity
import dev.velqios.desktop.ui.settings.AppSettingsActivity
import java.util.Timer
import java.util.TimerTask

class VelqiSessionService : Service() {
    private var batteryTimer: Timer? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                SessionManager.stopSession()
                stopForeground(STOP_FOREGROUND_REMOVE)
                stopSelf()
                return START_NOT_STICKY
            }
            else -> {
                val w = intent?.getIntExtra(EXTRA_WIDTH, 1280) ?: 1280
                val h = intent?.getIntExtra(EXTRA_HEIGHT, 800) ?: 800
                startAsForeground()
                SessionManager.startSessionInternal(w, h)
                startBatteryExporter()
                return START_STICKY
            }
        }
    }

    override fun onDestroy() {
        batteryTimer?.cancel()
        batteryTimer = null
        super.onDestroy()
    }

    private fun startBatteryExporter() {
        batteryTimer?.cancel()
        batteryTimer = Timer("VelqiBatteryExport", true).apply {
            scheduleAtFixedRate(object : TimerTask() {
                override fun run() {
                    SessionManager.refreshBatteryTelemetry()
                }
            }, 2_000L, 60_000L)
        }
    }

    private fun startAsForeground() {
        val notif = buildNotification()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startForeground(NOTIF_ID, notif, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
        } else {
            startForeground(NOTIF_ID, notif)
        }
    }

    private fun buildNotification(): Notification {
        val resumeIntent = Intent(this, DesktopActivity::class.java).apply {
            flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
        }
        val resumePi = PendingIntent.getActivity(
            this, 1, resumeIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val settingsIntent = Intent(this, AppSettingsActivity::class.java)
        val settingsPi = PendingIntent.getActivity(
            this, 2, settingsIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        val stopIntent = Intent(this, VelqiSessionService::class.java).apply { action = ACTION_STOP }
        val stopPi = PendingIntent.getService(
            this, 3, stopIntent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )

        return NotificationCompat.Builder(this, VelqiApplication.CHANNEL_SESSION)
            .setSmallIcon(R.drawable.ic_velqi_logo)
            .setContentTitle("VelqiOS Desktop is running")
            .setContentText("Tap to resume desktop session")
            .setOngoing(true)
            .setSilent(true)
            .setContentIntent(resumePi)
            .addAction(0, "Resume", resumePi)
            .addAction(0, "Settings", settingsPi)
            .addAction(0, "Stop", stopPi)
            .build()
    }

    companion object {
        private const val NOTIF_ID = 2010
        private const val ACTION_START = "dev.velqios.desktop.action.START_SESSION"
        private const val ACTION_STOP = "dev.velqios.desktop.action.STOP_SESSION"
        private const val EXTRA_WIDTH = "width"
        private const val EXTRA_HEIGHT = "height"

        fun start(context: Context, width: Int, height: Int) {
            val i = Intent(context, VelqiSessionService::class.java).apply {
                action = ACTION_START
                putExtra(EXTRA_WIDTH, width)
                putExtra(EXTRA_HEIGHT, height)
            }
            ContextCompat.startForegroundService(context, i)
        }

        fun stop(context: Context) {
            context.stopService(Intent(context, VelqiSessionService::class.java))
        }
    }
}
