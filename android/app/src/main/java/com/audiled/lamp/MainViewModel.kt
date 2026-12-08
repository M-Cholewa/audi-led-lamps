package com.audiled.lamp

import android.app.Application
import android.content.Context
import android.net.Uri
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.audiled.lamp.model.DeviceInfo
import com.audiled.lamp.model.DeviceSettings
import com.audiled.lamp.network.ApiClient
import com.audiled.lamp.network.WifiController
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

data class WifiNetwork(val ssid: String, val role: String)

class MainViewModel(app: Application) : AndroidViewModel(app) {

    private var api = ApiClient()
    private val wifi = WifiController(app)
    private val prefs = app.getSharedPreferences("audi_led", Context.MODE_PRIVATE)

    private val _networks = MutableStateFlow<List<WifiNetwork>>(emptyList())
    val networks = _networks.asStateFlow()

    private val _connected = MutableStateFlow<DeviceInfo?>(null)
    val connected = _connected.asStateFlow()

    private val _scanning = MutableStateFlow(false)
    val scanning = _scanning.asStateFlow()

    private val _busy = MutableStateFlow(false)
    val busy = _busy.asStateFlow()

    private val _message = MutableStateFlow<String?>(null)
    val message = _message.asStateFlow()

    /** null when idle; 0f..1f while a firmware upload is in progress. */
    private val _progress = MutableStateFlow<Float?>(null)
    val progress = _progress.asStateFlow()

    fun scan() {
        viewModelScope.launch {
            _scanning.value = true
            try {
                val ssids = wifi.scanNetworks()
                _networks.value = ssids.map { WifiNetwork(it, getRole(it)) }
            } catch (e: Exception) {
                _message.value = "Skanowanie nie powiodło się: ${e.message}"
            } finally {
                _scanning.value = false
            }
        }
    }

    fun setRole(ssid: String, role: String) {
        prefs.edit().putString(roleKey(ssid), role).apply()
        _networks.value = _networks.value.map {
            if (it.ssid == ssid) it.copy(role = role) else it
        }
    }

    fun connect(ssid: String) {
        viewModelScope.launch {
            _busy.value = true
            _message.value = "Łączenie z $ssid ..."
            if (connectAndPrepare(ssid)) {
                loadInfo()
            } else {
                _message.value = "Nie udało się połączyć z $ssid"
                _busy.value = false
            }
        }
    }

    fun disconnect() {
        wifi.disconnect()
        api = ApiClient()
        _connected.value = null
        _message.value = "Rozłączono"
    }

    fun loadInfo() {
        viewModelScope.launch {
            _busy.value = true
            try {
                _connected.value = withContext(Dispatchers.IO) { api.getInfo() }
                _message.value = "Połączono z urządzeniem"
            } catch (e: Exception) {
                _message.value = "Błąd odczytu: ${e.javaClass.simpleName}: ${e.message}"
            } finally {
                _busy.value = false
            }
        }
    }

    fun saveSettings(s: DeviceSettings) {
        viewModelScope.launch {
            _busy.value = true
            try {
                val saved = withContext(Dispatchers.IO) { api.putSettings(s) }
                _connected.value = _connected.value?.copy(settings = saved)
                _message.value = "Ustawienia zapisane"
            } catch (e: Exception) {
                _message.value = "Błąd zapisu: ${e.javaClass.simpleName}: ${e.message}"
            } finally {
                _busy.value = false
            }
        }
    }

    /** Upload firmware to the currently connected device. */
    fun updateFirmware(uri: Uri) {
        val ssid = _connected.value?.ssid ?: ""
        viewModelScope.launch {
            _busy.value = true
            try {
                uploadToCurrent(uri)
                _message.value = "Firmware wgrany — czekam na restart"
                reconnectAfterOta(ssid)
            } catch (e: Exception) {
                _message.value = "Błąd OTA: ${e.javaClass.simpleName}: ${e.message}"
            } finally {
                _progress.value = null
                _busy.value = false
            }
        }
    }

    /** Sequentially updates the LEFT then the RIGHT controller. */
    fun updateBoth(leftSsid: String, rightSsid: String, uri: Uri) {
        viewModelScope.launch {
            _busy.value = true
            try {
                for (ssid in listOf(leftSsid, rightSsid)) {
                    _message.value = "Aktualizuję $ssid ..."
                    if (!connectAndPrepare(ssid)) {
                        _message.value = "Nie udało się połączyć z $ssid — przerwano"
                        return@launch
                    }
                    uploadToCurrent(uri)
                    reconnectAfterOta(ssid)
                    wifi.disconnect()
                    delay(1500)
                }
                _message.value = "Oba sterowniki zaktualizowane"
            } catch (e: Exception) {
                _message.value = "Błąd: ${e.message}"
            } finally {
                _progress.value = null
                _busy.value = false
            }
        }
    }

    fun clearMessage() {
        _message.value = null
    }

    /** Connects to a controller and rebuilds the HTTP client bound to its network. */
    private suspend fun connectAndPrepare(ssid: String): Boolean {
        val network = wifi.connect(ssid, DEFAULT_PASSWORD) ?: return false
        api = ApiClient(network = network)
        delay(500) // let DHCP/IP settle before the first request
        return true
    }

    private suspend fun uploadToCurrent(uri: Uri) {
        val resolver = getApplication<Application>().contentResolver
        val size = resolver.openAssetFileDescriptor(uri, "r")?.length ?: -1L
        val stream = resolver.openInputStream(uri)
            ?: throw IllegalStateException("Nie można otworzyć pliku")
        _progress.value = 0f
        stream.use { input ->
            withContext(Dispatchers.IO) {
                api.uploadFirmware(input, size) { written ->
                    if (size > 0) {
                        _progress.value = (written.toFloat() / size.toFloat()).coerceIn(0f, 1f)
                    }
                }
            }
        }
        _progress.value = null
    }

    /** After OTA the device reboots and its SoftAP briefly disappears; reconnect and re-read info. */
    private suspend fun reconnectAfterOta(ssid: String) {
        if (ssid.isEmpty()) {
            _message.value = "Urządzenie zrestartowane — kliknij Połącz, aby odczytać wersję"
            return
        }
        var connected = false
        for (i in 0 until 15) { // up to ~30 s
            delay(2000)
            _message.value = "Restart urządzenia... próba połączenia ${i + 1}"
            if (connectAndPrepare(ssid)) {
                connected = true
                break
            }
        }
        if (connected) {
            loadInfo()
        } else {
            _message.value = "Urządzenie wróciło, ale nie połączono — kliknij Połącz"
        }
    }

    private fun roleKey(ssid: String) = "role_$ssid"
    private fun getRole(ssid: String) = prefs.getString(roleKey(ssid), "") ?: ""

    companion object {
        const val DEFAULT_PASSWORD = "audi-led123"
    }
}
