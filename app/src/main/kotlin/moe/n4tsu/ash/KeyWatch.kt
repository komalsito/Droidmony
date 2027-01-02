package moe.n4tsu.ash

import android.accessibilityservice.AccessibilityService
import android.content.*
import android.provider.Settings
import android.view.KeyEvent
import android.view.accessibility.AccessibilityEvent

/** Android keeps some keys of a keyboard to itself, whatever app is in front: the one with HarmonyOS' or Windows' sign and all that is pressed with it, Alt+Tab, Print. Only a service for accessibility is asked before it. This one hands them to
    HarmonyOS while that is in front and leaves all others alone; it does not ask to see what is on the screen. In the same process as HarmonyOS' window (Main.early). */
class KeyWatch : AccessibilityService() {
    override fun onServiceConnected() { android.util.Log.i("msh", "keys: asked before Android") }
    override fun onKeyEvent(e: KeyEvent): Boolean = Main.front?.early(e) ?: false
    override fun onAccessibilityEvent(e: AccessibilityEvent?) {}
    override fun onInterrupt() {}

    companion object {
        fun on(c: Context): Boolean { val me = ComponentName(c, KeyWatch::class.java); return (Settings.Secure.getString(c.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: "").split(':').any { ComponentName.unflattenFromString(it) == me } }
        /** Android's list of such services; there is no way to ask for one directly. */
        fun open(c: Context) { try { c.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } catch (e: ActivityNotFoundException) { Limits.details(c) } }
    }
}
