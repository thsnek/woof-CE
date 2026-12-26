package dev.velqios.desktop.ui.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Keyboard
import androidx.compose.material.icons.outlined.KeyboardArrowDown
import androidx.compose.material.icons.outlined.KeyboardArrowUp
import androidx.compose.material.icons.outlined.Mouse
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material.icons.outlined.TouchApp
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.unit.dp
import dev.velqios.desktop.data.InputModePref
import dev.velqios.desktop.input.KeysymMapper

@Composable
fun KeyboardAccessoryBar(
    expanded: Boolean,
    inputMode: InputModePref,
    ctrlSticky: Boolean,
    altSticky: Boolean,
    superSticky: Boolean,
    onToggleExpanded: () -> Unit,
    onToggleKeyboard: () -> Unit,
    onCycleInputMode: () -> Unit,
    onToggleCtrl: () -> Unit,
    onToggleAlt: () -> Unit,
    onToggleSuper: () -> Unit,
    onSendKeyTap: (Int) -> Unit,
    onOpenAppSettings: () -> Unit,
    modifier: Modifier = Modifier
) {
    if (!expanded) {
        Box(
            modifier = modifier
                .padding(end = 8.dp, bottom = 6.dp)
                .clip(RoundedCornerShape(8.dp))
                .background(MaterialTheme.colorScheme.surfaceContainerHigh.copy(alpha = 0.88f))
                .clickable(onClick = onToggleExpanded)
                .padding(horizontal = 10.dp, vertical = 6.dp)
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Icon(
                    imageVector = Icons.Outlined.KeyboardArrowUp,
                    contentDescription = "Expand toolbar",
                    tint = MaterialTheme.colorScheme.onSurface,
                    modifier = Modifier.size(18.dp)
                )
                Icon(
                    imageVector = Icons.Outlined.Keyboard,
                    contentDescription = null,
                    tint = MaterialTheme.colorScheme.primary,
                    modifier = Modifier.size(16.dp)
                )
            }
        }
        return
    }

    Surface(
        color = MaterialTheme.colorScheme.surfaceContainerLow.copy(alpha = 0.96f),
        tonalElevation = 2.dp,
        modifier = modifier.fillMaxWidth()
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(44.dp)
                .horizontalScroll(rememberScrollState())
                .padding(horizontal = 8.dp, vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            AccessoryIconKey(
                icon = Icons.Outlined.KeyboardArrowDown,
                desc = "Collapse toolbar",
                onClick = onToggleExpanded
            )
            AccessoryIconKey(
                icon = Icons.Outlined.Keyboard,
                desc = "Toggle keyboard",
                active = false,
                onClick = onToggleKeyboard
            )
            AccessoryChip(
                label = when (inputMode) {
                    InputModePref.DIRECT_TOUCH -> "Touch"
                    InputModePref.VIRTUAL_TRACKPAD -> "Trackpad"
                    InputModePref.MOUSE -> "Mouse"
                },
                icon = if (inputMode == InputModePref.DIRECT_TOUCH) Icons.Outlined.TouchApp else Icons.Outlined.Mouse,
                active = true,
                onClick = onCycleInputMode
            )
            AccessoryKey("Esc") { onSendKeyTap(KeysymMapper.XK_ESCAPE) }
            AccessoryKey("Tab") { onSendKeyTap(KeysymMapper.XK_TAB) }
            AccessoryKey("Ctrl", active = ctrlSticky, onClick = onToggleCtrl)
            AccessoryKey("Alt", active = altSticky, onClick = onToggleAlt)
            AccessoryKey("Super", active = superSticky, onClick = onToggleSuper)
            AccessoryKey("←") { onSendKeyTap(KeysymMapper.XK_LEFT) }
            AccessoryKey("↑") { onSendKeyTap(KeysymMapper.XK_UP) }
            AccessoryKey("↓") { onSendKeyTap(KeysymMapper.XK_DOWN) }
            AccessoryKey("→") { onSendKeyTap(KeysymMapper.XK_RIGHT) }
            AccessoryKey("Home") { onSendKeyTap(KeysymMapper.XK_HOME) }
            AccessoryKey("End") { onSendKeyTap(KeysymMapper.XK_END) }
            AccessoryIconKey(
                icon = Icons.Outlined.Settings,
                desc = "Velqi App Settings",
                onClick = onOpenAppSettings
            )
        }
    }
}

@Composable
private fun AccessoryKey(label: String, active: Boolean = false, onClick: () -> Unit) {
    val bg = if (active) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh
    val fg = if (active) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
    Box(
        modifier = Modifier
            .height(34.dp)
            .clip(RoundedCornerShape(7.dp))
            .background(bg)
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(text = label, style = MaterialTheme.typography.labelLarge, color = fg)
    }
}

@Composable
private fun AccessoryChip(
    label: String,
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    active: Boolean,
    onClick: () -> Unit
) {
    val bg = if (active) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh
    val fg = if (active) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
    Row(
        modifier = Modifier
            .height(34.dp)
            .clip(RoundedCornerShape(7.dp))
            .background(bg)
            .clickable(onClick = onClick)
            .padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        Icon(imageVector = icon, contentDescription = null, tint = fg, modifier = Modifier.size(16.dp))
        Text(text = label, style = MaterialTheme.typography.labelLarge, color = fg)
    }
}

@Composable
private fun AccessoryIconKey(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    desc: String,
    active: Boolean = false,
    onClick: () -> Unit
) {
    val bg = if (active) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceContainerHigh
    val fg = if (active) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
    Box(
        modifier = Modifier
            .size(34.dp)
            .clip(RoundedCornerShape(7.dp))
            .background(bg)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Icon(imageVector = icon, contentDescription = desc, tint = fg, modifier = Modifier.size(18.dp))
    }
}
