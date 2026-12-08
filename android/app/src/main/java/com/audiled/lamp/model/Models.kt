package com.audiled.lamp.model

data class DeviceInfo(
    val deviceId: String,
    val ssid: String,
    val fwVersion: String,
    val fwDate: String,
    val fwTime: String,
    val idfVersion: String,
    val runningPartition: String,
    val bootPartition: String,
    val rollbackAvailable: Boolean,
    val settings: DeviceSettings,
)

data class DeviceSettings(
    val role: String = "",
    val brightness: Int = 255,
    val whiteR: Int = 0,
    val whiteG: Int = 0,
    val whiteB: Int = 0,
    val whiteW: Int = 255,
    val signalR: Int = 255,
    val signalG: Int = 32,
    val signalB: Int = 0,
    val signalSpeedMs: Int = 15,
    val signalStyle: Int = 0,
    val signalOverride: Int = 0,
    val timeoutMs: Int = 1500,
    val ledCount: Int = 30,
    val apPassword: String = "audi-led123",
)
