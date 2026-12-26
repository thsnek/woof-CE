package dev.velqios.desktop.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

// Restrained Velqi OS 0.2.1 sage & charcoal design tokens (mirrors velqi/libs/velqi/VelqiTheme.cpp)
val VelqiSageLight = Color(0xFF4B755D)
val VelqiSageDark = Color(0xFF88B899)
val VelqiSageContainerDark = Color(0xFF283D32)
val VelqiSageContainerLight = Color(0xFFD9EAE0)

private val VelqiDarkColorScheme = darkColorScheme(
    primary = VelqiSageDark,
    onPrimary = Color(0xFF0E2116),
    primaryContainer = VelqiSageContainerDark,
    onPrimaryContainer = Color(0xFFD4ECDC),
    secondary = Color(0xFFA7B5AD),
    onSecondary = Color(0xFF1A241F),
    secondaryContainer = Color(0xFF262A2C),
    onSecondaryContainer = Color(0xFFD5DDD8),
    background = Color(0xFF141617),
    onBackground = Color(0xFFE7EAE8),
    surface = Color(0xFF141617),
    onSurface = Color(0xFFE7EAE8),
    surfaceVariant = Color(0xFF222628),
    onSurfaceVariant = Color(0xFFA4ACA7),
    surfaceContainerLowest = Color(0xFF101213),
    surfaceContainerLow = Color(0xFF1A1D1E),
    surfaceContainer = Color(0xFF1E2224),
    surfaceContainerHigh = Color(0xFF252A2C),
    surfaceContainerHighest = Color(0xFF2E3437),
    outline = Color(0xFF434A46),
    outlineVariant = Color(0xFF2D3330),
    error = Color(0xFFE58A82),
    onError = Color(0xFF3E1210)
)

private val VelqiLightColorScheme = lightColorScheme(
    primary = VelqiSageLight,
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = VelqiSageContainerLight,
    onPrimaryContainer = Color(0xFF153122),
    secondary = Color(0xFF53635A),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFE4EAE6),
    onSecondaryContainer = Color(0xFF1F2B24),
    background = Color(0xFFF6F7F6),
    onBackground = Color(0xFF191C1A),
    surface = Color(0xFFF6F7F6),
    onSurface = Color(0xFF191C1A),
    surfaceVariant = Color(0xFFE5E9E6),
    onSurfaceVariant = Color(0xFF4D5651),
    surfaceContainerLowest = Color(0xFFFFFFFF),
    surfaceContainerLow = Color(0xFFF1F3F2),
    surfaceContainer = Color(0xFFEBEEEC),
    surfaceContainerHigh = Color(0xFFE4E8E5),
    surfaceContainerHighest = Color(0xFFDCE1DE),
    outline = Color(0xFF7A847E),
    outlineVariant = Color(0xFFCFD6D2),
    error = Color(0xFFB33B34),
    onError = Color(0xFFFFFFFF)
)

private val VelqiTypography = Typography(
    headlineLarge = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 28.sp, lineHeight = 34.sp),
    headlineMedium = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 22.sp, lineHeight = 28.sp),
    titleLarge = TextStyle(fontWeight = FontWeight.SemiBold, fontSize = 18.sp, lineHeight = 24.sp),
    titleMedium = TextStyle(fontWeight = FontWeight.Medium, fontSize = 15.sp, lineHeight = 21.sp),
    bodyLarge = TextStyle(fontWeight = FontWeight.Normal, fontSize = 15.sp, lineHeight = 22.sp),
    bodyMedium = TextStyle(fontWeight = FontWeight.Normal, fontSize = 14.sp, lineHeight = 20.sp),
    labelLarge = TextStyle(fontWeight = FontWeight.Medium, fontSize = 13.sp, lineHeight = 18.sp),
    labelMedium = TextStyle(fontWeight = FontWeight.Medium, fontSize = 12.sp, lineHeight = 16.sp)
)

@Composable
fun VelqiAndroidTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    content: @Composable () -> Unit
) {
    MaterialTheme(
        colorScheme = if (darkTheme) VelqiDarkColorScheme else VelqiLightColorScheme,
        typography = VelqiTypography,
        content = content
    )
}
