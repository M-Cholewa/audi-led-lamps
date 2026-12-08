package com.audiled.lamp.network

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.os.Build
import kotlinx.coroutines.delay
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

/**
 * Discovers the AUDI-LED-* SoftAPs and connects to one of them without
 * leaving the app (Android 10+, via WifiNetworkSpecifier).
 */
class WifiController(context: Context) {

    private val app = context.applicationContext
    private val wifiManager = app.getSystemService(Context.WIFI_SERVICE) as WifiManager
    private val cm = app.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager

    private var activeCallback: ConnectivityManager.NetworkCallback? = null

    /** Returns distinct SSIDs starting with [prefix] (last known scan + fresh trigger). */
    suspend fun scanNetworks(prefix: String = "AUDI-LED-"): List<String> {
        @Suppress("DEPRECATION")
        wifiManager.startScan()
        delay(1500)
        @Suppress("DEPRECATION")
        val results = wifiManager.scanResults ?: emptyList()
        return results
            .mapNotNull { it.SSID }
            .filter { it.startsWith(prefix) }
            .distinct()
            .sorted()
    }

    /**
     * Connects to the given SoftAP and returns the [Network] to bind HTTP to,
     * or null on failure. On Android 9 and below this always returns null
     * (manual connection required).
     */
    suspend fun connect(ssid: String, password: String): Network? {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return null
        }

        disconnect()

        val specifier = WifiNetworkSpecifier.Builder()
            .setSsid(ssid)
            .setWpa2Passphrase(password)
            .build()

        val request = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .setNetworkSpecifier(specifier)
            .build()

        return suspendCancellableCoroutine { cont ->
            val callback = object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    activeCallback = this
                    cm.bindProcessToNetwork(network)
                    if (cont.isActive) cont.resume(network)
                }

                override fun onUnavailable() {
                    activeCallback = null
                    if (cont.isActive) cont.resume(null)
                }
            }
            activeCallback = callback
            cm.requestNetwork(request, callback)
        }
    }

    fun disconnect() {
        activeCallback?.let { cm.unregisterNetworkCallback(it) }
        activeCallback = null
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            cm.bindProcessToNetwork(null)
        }
    }
}
