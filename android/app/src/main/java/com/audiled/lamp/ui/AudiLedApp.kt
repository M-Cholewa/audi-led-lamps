package com.audiled.lamp.ui

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.PowerSettingsNew
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.SystemUpdate
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.audiled.lamp.MainViewModel
import com.audiled.lamp.WifiNetwork
import com.audiled.lamp.model.DeviceInfo
import com.audiled.lamp.model.DeviceSettings

@Composable
fun AudiLedApp(
    viewModel: MainViewModel,
    hasPermissions: Boolean,
    onRequestPermissions: () -> Unit,
) {
    val networks by viewModel.networks.collectAsState()
    val connected by viewModel.connected.collectAsState()
    val scanning by viewModel.scanning.collectAsState()
    val busy by viewModel.busy.collectAsState()
    val message by viewModel.message.collectAsState()
    val progress by viewModel.progress.collectAsState()

    val snackbarHostState = remember { SnackbarHostState() }

    LaunchedEffect(message) {
        message?.let {
            snackbarHostState.showSnackbar(it)
            viewModel.clearMessage()
        }
    }

    Scaffold(
        snackbarHost = { SnackbarHost(snackbarHostState) },
        topBar = { AppBar(connected) },
    ) { padding ->
        Box(modifier = Modifier.fillMaxSize().padding(padding)) {
            when {
                !hasPermissions -> PermissionScreen(onRequestPermissions)
                connected != null -> DeviceScreen(connected!!, busy, progress, viewModel)
                else -> DiscoveryScreen(networks, scanning, busy, viewModel)
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun AppBar(connected: DeviceInfo?) {
    TopAppBar(
        title = {
            Text(
                text = connected?.let { "${it.ssid}" } ?: "Audi LED Lamps",
                fontWeight = FontWeight.Bold,
            )
        },
    )
}

/* ------------------------------------------------------------------------- */
/* Permission                                                                */
/* ------------------------------------------------------------------------- */

@Composable
private fun PermissionScreen(onRequest: () -> Unit) {
    Column(
        modifier = Modifier.fillMaxSize().padding(24.dp),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text("Do wykrycia sterowników potrzebna jest zgoda na lokalizację.",
            style = MaterialTheme.typography.bodyLarge)
        Spacer(Modifier.height(16.dp))
        Button(onClick = onRequest) { Text("Przyznaj uprawnienia") }
    }
}

/* ------------------------------------------------------------------------- */
/* Discovery                                                                 */
/* ------------------------------------------------------------------------- */

@Composable
private fun DiscoveryScreen(
    networks: List<WifiNetwork>,
    scanning: Boolean,
    busy: Boolean,
    viewModel: MainViewModel,
) {
    var fileName by remember { mutableStateOf<String?>(null) }
    val fileLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            fileName = uri.lastPathSegment
            val left = networks.firstOrNull { it.role == "LEWE" }?.ssid
            val right = networks.firstOrNull { it.role == "PRAWE" }?.ssid
            if (left != null && right != null) {
                viewModel.updateBoth(left, right, uri)
            }
        }
    }

    val left = networks.firstOrNull { it.role == "LEWE" }
    val right = networks.firstOrNull { it.role == "PRAWE" }

    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = androidx.compose.foundation.layout.PaddingValues(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        item {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Button(onClick = { viewModel.scan() }, enabled = !scanning && !busy) {
                    if (scanning) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(18.dp),
                            strokeWidth = 2.dp,
                            color = Color.White,
                        )
                    } else {
                        Icon(Icons.Filled.Refresh, contentDescription = null)
                    }
                    Spacer(Modifier.width(8.dp))
                    Text(if (scanning) "Skanuję..." else "Skanuj")
                }
                Spacer(Modifier.width(12.dp))
                Text(
                    "Znalezione: ${networks.size}",
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
        }

        if (networks.isEmpty() && !scanning) {
            item {
                Text(
                    "Nie znaleziono sieci AUDI-LED-*. Upewnij się, że sterowniki " +
                        "są zasilane i włączone.",
                    style = MaterialTheme.typography.bodyMedium,
                )
            }
        }

        items(networks, key = { it.ssid }) { network ->
            NetworkCard(
                network = network,
                busy = busy,
                onRoleSelected = { role -> viewModel.setRole(network.ssid, role) },
                onConnect = { viewModel.connect(network.ssid) },
            )
        }

        item {
            HorizontalDivider(Modifier.padding(vertical = 8.dp))
            Text("Aktualizacja obu sterowników", style = MaterialTheme.typography.titleMedium)
            val ready = left != null && right != null
            if (ready) {
                Spacer(Modifier.height(4.dp))
                Text(
                    "LEWE: ${left?.ssid}   •   PRAWE: ${right?.ssid}",
                    style = MaterialTheme.typography.bodySmall,
                )
                Spacer(Modifier.height(8.dp))
                OutlinedButton(
                    onClick = { fileLauncher.launch(arrayOf("*/*")) },
                    enabled = !busy,
                ) {
                    Icon(Icons.Filled.SystemUpdate, contentDescription = null)
                    Spacer(Modifier.width(8.dp))
                    Text(fileName ?: "Wybierz firmware (.bin)")
                }
            } else {
                val missing = mutableListOf<String>()
                if (left == null) missing.add("LEWE")
                if (right == null) missing.add("PRAWE")
                Spacer(Modifier.height(4.dp))
                Text(
                    "Zaznacz role na kartach powyżej. Brakuje: ${missing.joinToString(" i ")}.",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
        }
    }
}

@Composable
private fun NetworkCard(
    network: WifiNetwork,
    busy: Boolean,
    onRoleSelected: (String) -> Unit,
    onConnect: () -> Unit,
) {
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            Text(network.ssid, style = MaterialTheme.typography.titleMedium)
            Spacer(Modifier.height(8.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Rola:", style = MaterialTheme.typography.bodyMedium)
                Spacer(Modifier.width(8.dp))
                FilterChip(
                    selected = network.role == "LEWE",
                    onClick = { onRoleSelected(if (network.role == "LEWE") "" else "LEWE") },
                    label = { Text("LEWE") },
                )
                Spacer(Modifier.width(8.dp))
                FilterChip(
                    selected = network.role == "PRAWE",
                    onClick = { onRoleSelected(if (network.role == "PRAWE") "" else "PRAWE") },
                    label = { Text("PRAWE") },
                )
                Spacer(Modifier.weight(1f))
                Button(onClick = onConnect, enabled = !busy) {
                    Text("Połącz")
                }
            }
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Device detail + settings + OTA                                            */
/* ------------------------------------------------------------------------- */

@Composable
private fun DeviceScreen(
    device: DeviceInfo,
    busy: Boolean,
    progress: Float?,
    viewModel: MainViewModel,
) {
    var settings by remember(device.settings) { mutableStateOf(device.settings) }
    var fileName by remember { mutableStateOf<String?>(null) }
    val fileLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            fileName = uri.lastPathSegment
            viewModel.updateFirmware(uri)
        }
    }

    Column(
        modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        InfoCard(device)

        HorizontalDivider()

        SettingsEditor(
            settings = settings,
            onSettingsChange = { settings = it },
            onSave = { viewModel.saveSettings(settings) },
            busy = busy,
        )

        HorizontalDivider()

        Text("Aktualizacja firmware", style = MaterialTheme.typography.titleMedium)
        Text(
            "Wybierz plik .bin skompilowany dla ESP32-C6. Po wgraniu urządzenie " +
                "uruchomi się ponownie; jeśli nowy firmware nie wstanie, nastąpi rollback.",
            style = MaterialTheme.typography.bodySmall,
        )
        Button(onClick = { fileLauncher.launch(arrayOf("*/*")) }, enabled = !busy) {
            Icon(Icons.Filled.SystemUpdate, contentDescription = null)
            Spacer(Modifier.width(8.dp))
            Text(fileName ?: "Wybierz firmware")
        }

        progress?.let {
            LinearProgressIndicator(
                progress = { it },
                modifier = Modifier.fillMaxWidth(),
            )
            Text(
                "Wgrywanie... ${(it * 100).toInt()}%",
                style = MaterialTheme.typography.bodySmall,
            )
        }

        OutlinedButton(
            onClick = { viewModel.disconnect() },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) {
            Icon(Icons.Filled.PowerSettingsNew, contentDescription = null)
            Spacer(Modifier.width(8.dp))
            Text("Rozłącz")
        }
    }
}

@Composable
private fun InfoCard(device: DeviceInfo) {
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            Text("Urządzenie", style = MaterialTheme.typography.titleMedium)
            Spacer(Modifier.height(8.dp))
            InfoRow("ID", device.deviceId)
            InfoRow("Sieć", device.ssid)
            InfoRow("Firmware", "${device.fwVersion}  (${device.fwDate} ${device.fwTime})")
            InfoRow("IDF", device.idfVersion)
            InfoRow("Partycja", "${device.runningPartition} / ${device.bootPartition}")
            InfoRow("Rollback", if (device.rollbackAvailable) "dostępny" else "brak")
        }
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row(Modifier.padding(vertical = 2.dp)) {
        Text(label, modifier = Modifier.width(96.dp), style = MaterialTheme.typography.bodySmall)
        Text(value, style = MaterialTheme.typography.bodySmall, fontWeight = FontWeight.Medium)
    }
}

@Composable
private fun SettingsEditor(
    settings: DeviceSettings,
    onSettingsChange: (DeviceSettings) -> Unit,
    onSave: () -> Unit,
    busy: Boolean,
) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text("Ustawienia", style = MaterialTheme.typography.titleMedium)

        RoleRow(
            role = settings.role,
            onRole = { onSettingsChange(settings.copy(role = it)) },
        )

        IntSlider("Jasność", settings.brightness, 0, 255) {
            onSettingsChange(settings.copy(brightness = it))
        }
        IntSlider("Prędkość animacji (ms)", settings.signalSpeedMs, 5, 200) {
            onSettingsChange(settings.copy(signalSpeedMs = it))
        }
        IntSlider("Powrót do bieli (ms)", settings.timeoutMs, 100, 5000) {
            onSettingsChange(settings.copy(timeoutMs = it))
        }
        IntSlider("Liczba pikseli", settings.ledCount, 1, 64) {
            onSettingsChange(settings.copy(ledCount = it))
        }

        StyleRow(
            style = settings.signalStyle,
            onStyle = { onSettingsChange(settings.copy(signalStyle = it)) },
        )

        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                "Symuluj kierunkowskaz",
                modifier = Modifier.weight(1f),
                style = MaterialTheme.typography.bodyMedium,
            )
            Switch(
                checked = settings.signalOverride == 1,
                onCheckedChange = { on ->
                    onSettingsChange(settings.copy(signalOverride = if (on) 1 else 0))
                },
            )
        }

        Text("Kolor bieli (R/G/B/W)", style = MaterialTheme.typography.bodyMedium)
        ColorSliders(
            r = settings.whiteR, g = settings.whiteG,
            b = settings.whiteB, w = settings.whiteW,
            onChange = { r, g, b, w ->
                onSettingsChange(settings.copy(whiteR = r, whiteG = g, whiteB = b, whiteW = w))
            },
        )

        Text("Kolor kierunkowskazu (R/G/B)", style = MaterialTheme.typography.bodyMedium)
        ColorSliders(
            r = settings.signalR, g = settings.signalG, b = settings.signalB,
            onChange = { r, g, b, _ ->
                onSettingsChange(settings.copy(signalR = r, signalG = g, signalB = b))
            },
        )

        Button(onClick = onSave, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
            Text("Zapisz ustawienia")
        }
    }
}

@Composable
private fun RoleRow(role: String, onRole: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text("Rola:", style = MaterialTheme.typography.bodyMedium)
        Spacer(Modifier.width(8.dp))
        Box {
            TextButton(onClick = { open = true }) { Text(role.ifBlank { "—" }) }
            DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                listOf("", "LEWE", "PRAWE").forEach {
                    DropdownMenuItem(
                        text = { Text(it.ifBlank { "—" }) },
                        onClick = { open = false; onRole(it) },
                    )
                }
            }
        }
    }
}

@Composable
private fun StyleRow(style: Int, onStyle: (Int) -> Unit) {
    var open by remember { mutableStateOf(false) }
    val names = listOf("Wypełnianie", "Biegnący punkt", "Miganie")
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text("Styl animacji:", style = MaterialTheme.typography.bodyMedium)
        Spacer(Modifier.width(8.dp))
        Box {
            TextButton(onClick = { open = true }) { Text(names.getOrElse(style) { names[0] }) }
            DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                names.forEachIndexed { i, name ->
                    DropdownMenuItem(
                        text = { Text(name) },
                        onClick = { open = false; onStyle(i) },
                    )
                }
            }
        }
    }
}

@Composable
private fun IntSlider(
    label: String,
    value: Int,
    min: Int,
    max: Int,
    onChange: (Int) -> Unit,
) {
    Column {
        Text("$label: $value", style = MaterialTheme.typography.bodySmall)
        Slider(
            value = value.toFloat(),
            onValueChange = { onChange(it.toInt()) },
            valueRange = min.toFloat()..max.toFloat(),
        )
    }
}

@Composable
private fun ColorSliders(
    r: Int,
    g: Int,
    b: Int,
    w: Int? = null,
    onChange: (Int, Int, Int, Int) -> Unit,
) {
    val white = w ?: 0
    IntSlider("R", r, 0, 255) { onChange(it, g, b, white) }
    IntSlider("G", g, 0, 255) { onChange(r, it, b, white) }
    IntSlider("B", b, 0, 255) { onChange(r, g, it, white) }
    if (w != null) {
        IntSlider("W", white, 0, 255) { onChange(r, g, b, it) }
    }
}
