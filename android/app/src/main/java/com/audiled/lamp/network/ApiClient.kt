package com.audiled.lamp.network

import android.net.Network
import com.audiled.lamp.model.DeviceInfo
import com.audiled.lamp.model.DeviceSettings
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody
import okhttp3.RequestBody.Companion.toRequestBody
import okio.BufferedSink
import org.json.JSONObject
import java.io.IOException
import java.io.InputStream
import java.util.concurrent.TimeUnit

/**
 * HTTP client for a single ESP32 controller. The device is always reachable
 * at 192.168.4.1 once the phone is connected to its SoftAP.
 */
class ApiClient(
    private val host: String = "192.168.4.1",
    network: Network? = null,
) {

    private val base = "http://$host"

    private val client = OkHttpClient.Builder()
        .apply {
            if (network != null) {
                // Route all sockets through the ESP32's network explicitly.
                socketFactory(network.socketFactory)
            }
        }
        .connectTimeout(10, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .writeTimeout(180, TimeUnit.SECONDS)
        .build()

    fun getInfo(): DeviceInfo {
        val json = get("/api/info")
        val settings = parseSettings(json.getJSONObject("settings"))
        return DeviceInfo(
            deviceId = json.getString("device_id"),
            ssid = json.getString("ssid"),
            fwVersion = json.getString("fw_version"),
            fwDate = json.getString("fw_date"),
            fwTime = json.getString("fw_time"),
            idfVersion = json.getString("idf_version"),
            runningPartition = json.getString("running_partition"),
            bootPartition = json.getString("boot_partition"),
            rollbackAvailable = json.optBoolean("rollback_available", false),
            settings = settings,
        )
    }

    fun getSettings(): DeviceSettings = parseSettings(get("/api/settings"))

    fun putSettings(s: DeviceSettings): DeviceSettings {
        val body = settingsToJson(s).toString()
            .toRequestBody("application/json; charset=utf-8".toMediaType())
        return parseSettings(request("/api/settings", "PUT", body))
    }

    /** Uploads firmware to /api/ota. Throws IOException on any failure. */
    fun uploadFirmware(input: InputStream, size: Long, onProgress: (Long) -> Unit) {
        val body = object : RequestBody() {
            override fun contentType() = "application/octet-stream".toMediaType()
            override fun contentLength(): Long = if (size > 0) size else -1L
            override fun writeTo(sink: BufferedSink) {
                val buffer = ByteArray(8192)
                var written = 0L
                while (true) {
                    val n = input.read(buffer)
                    if (n == -1) break
                    sink.write(buffer, 0, n)
                    written += n
                    onProgress(written)
                }
            }
        }

        val request = Request.Builder().url("$base/api/ota").post(body).build()
        client.newCall(request).execute().use { resp ->
            val text = resp.body?.string() ?: ""
            if (!resp.isSuccessful) {
                throw IOException("OTA HTTP ${resp.code}: $text")
            }
        }
    }

    private fun get(path: String): JSONObject = request(path, "GET", null)

    private fun request(path: String, method: String, body: RequestBody?): JSONObject {
        val builder = Request.Builder().url(base + path)
        when (method) {
            "GET" -> builder.get()
            "PUT" -> builder.put(body!!)
            else -> error("unsupported method")
        }
        client.newCall(builder.build()).execute().use { resp ->
            val text = resp.body?.string() ?: ""
            if (!resp.isSuccessful) {
                throw IOException("HTTP ${resp.code}: $text")
            }
            return JSONObject(text)
        }
    }

    private fun parseSettings(j: JSONObject): DeviceSettings {
        val white = j.optJSONObject("white") ?: JSONObject()
        val signal = j.optJSONObject("signal") ?: JSONObject()
        return DeviceSettings(
            role = j.optString("role", ""),
            brightness = j.optInt("brightness", 255),
            whiteR = white.optInt("r", 0),
            whiteG = white.optInt("g", 0),
            whiteB = white.optInt("b", 0),
            whiteW = white.optInt("w", 255),
            signalR = signal.optInt("r", 255),
            signalG = signal.optInt("g", 32),
            signalB = signal.optInt("b", 0),
            signalSpeedMs = j.optInt("signal_speed_ms", 15),
            signalStyle = j.optInt("signal_style", 0),
            signalOverride = j.optInt("signal_override", 0),
            timeoutMs = j.optInt("timeout_ms", 1500),
            ledCount = j.optInt("led_count", 30),
            apPassword = j.optString("ap_password", "audi-led123"),
        )
    }

    private fun settingsToJson(s: DeviceSettings): JSONObject {
        val white = JSONObject()
            .put("r", s.whiteR).put("g", s.whiteG)
            .put("b", s.whiteB).put("w", s.whiteW)
        val signal = JSONObject()
            .put("r", s.signalR).put("g", s.signalG).put("b", s.signalB)
        return JSONObject()
            .put("role", s.role)
            .put("brightness", s.brightness)
            .put("white", white)
            .put("signal", signal)
            .put("signal_speed_ms", s.signalSpeedMs)
            .put("signal_style", s.signalStyle)
            .put("signal_override", s.signalOverride)
            .put("timeout_ms", s.timeoutMs)
            .put("led_count", s.ledCount)
            .put("ap_password", s.apPassword)
    }
}
