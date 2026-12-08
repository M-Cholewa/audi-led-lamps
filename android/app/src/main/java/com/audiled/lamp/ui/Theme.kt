package com.audiled.lamp.ui

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val LightColors = lightColorScheme(
    primary = Color(0xFFE65100),
    secondary = Color(0xFF455A64),
    tertiary = Color(0xFFFFB300),
)

private val DarkColors = darkColorScheme(
    primary = Color(0xFFFF9800),
    secondary = Color(0xFF90A4AE),
    tertiary = Color(0xFFFFC107),
)

@Composable
fun AudiLedTheme(content: @Composable () -> Unit) {
    val colors = if (isSystemInDarkTheme()) DarkColors else LightColors
    MaterialTheme(colorScheme = colors, content = content)
}
