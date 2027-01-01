package moe.n4tsu.ash

/** Settings for the driver HarmonyOS draws with, determined on Android's side. */
object Gpu {
    @JvmStatic private external fun hint(): Int
    @JvmStatic private external fun maleoon(): Int
    /** The family of a Maleoon GPU (droidmony.Maleoon); null where it cannot be told. */
    fun family(): String? { val id = try { System.loadLibrary("gpu"); maleoon() } catch (e: Throwable) { android.util.Log.w("msh", "gpu", e); 0 }
        return (droidmony.Maleoon.family(id) ?: droidmony.Maleoon.android()).also { android.util.Log.i("msh", "Maleoon ${"%08x".format(id)}: $it") } }
    @JvmStatic fun environment(): Map<String, String> = try {
        droidmony.Graphics.environment(android.os.Build.SOC_MODEL, java.io.File("/dev/mali0").exists()) {
            System.loadLibrary("gpu"); val h = hint()
            if (h >= 0) android.util.Log.i("msh", "Adreno 740: Android's driver ${if (h == 1) "sets" else "does not set"} the hint for compressed pictures")
            h
        }
    } catch (e: Throwable) { android.util.Log.w("msh", "gpu", e); emptyMap() }
}
