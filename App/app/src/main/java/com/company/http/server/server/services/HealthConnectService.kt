package com.company.http.server.server.services

import android.content.Context
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.metadata.Device
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.records.metadata.Metadata
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import timber.log.Timber
import java.time.Instant
import java.time.ZoneId

class HealthConnectService(private val context: Context) {

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val writeMutex = Mutex()
    private var lastEndTime: Instant? = null

    private fun obtainClient(): HealthConnectClient? {
        val status = HealthConnectClient.getSdkStatus(context)
        if (status != HealthConnectClient.SDK_AVAILABLE) {
            Timber.w("Health Connect SDK not available (status=$status)")
            return null
        }
        return HealthConnectClient.getOrCreate(context)
    }

    fun enqueueSteps(delta: Long, stepsAbs: Long? = null) {
        if (delta <= 0L) return

        scope.launch {
            writeMutex.withLock {
                try {
                    val client = obtainClient() ?: return@withLock

                    val writePermission = HealthPermission.getWritePermission(StepsRecord::class)
                    val granted = client.permissionController.getGrantedPermissions()
                    if (writePermission !in granted) {
                        Timber.w("Missing WRITE_STEPS permission; skipping Health Connect insert (delta=$delta)")
                        return@withLock
                    }

                    val now = Instant.now()
                    val start = lastEndTime
                        ?.takeIf { it.isBefore(now) && it.isAfter(now.minusSeconds(3600)) }
                        ?: now.minusSeconds(60)

                    val zoneId = ZoneId.systemDefault()
                    val startOffset = zoneId.rules.getOffset(start)
                    val endOffset = zoneId.rules.getOffset(now)

                    val record = StepsRecord(
                        count = delta,
                        startTime = start,
                        endTime = now,
                        startZoneOffset = startOffset,
                        endZoneOffset = endOffset,
                        metadata = Metadata.autoRecorded(
                            device = Device(type = Device.TYPE_WATCH)
                        )
                    )

                    client.insertRecords(listOf(record))
                    lastEndTime = now
                    Timber.d("Health Connect insert OK: delta=$delta, abs=$stepsAbs, window=[$start, $now]")
                } catch (e: Exception) {
                    Timber.e(e, "Failed to insert StepsRecord into Health Connect")
                }
            }
        }
    }
}
