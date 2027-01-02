package droidmony

/** The renderer and driver settings to apply before HarmonyOS starts. */
object Graphics {
    private const val DISABLE_DDGR = "persist.rosen.disableddgr.enabled"
    private const val GPU_API = "persist.sys.graphic.GpuApitype"

    /** On the Kirin 9000E's Mali-G78, DDGR leaves holes in glyphs and icons.
     * MateBook sets GpuApitype before msh.para is read. Use the firmware's
     * Vulkan fallback switch instead, unless the user chose a renderer.
     *
     * The same on HUAWEI's own GPU (`maleoon`): there the driver is from a newer firmware than the kernel, and DDGR uses more of what
     * only HUAWEI's GPUs have (object groups, data graphs) than the plain renderer does. */
    fun bootParameters(pc: Boolean, mali: Boolean, maleoon: Boolean, hardware: String, soc: String, custom: String): String {
        if (!pc || !mali && !maleoon) return custom
        // On the WGRR-W19, SOC_MODEL is just "kirin" but HARDWARE is "kirin9000E".
        fun kirin9000e(name: String) = name.trim().replace(" ", "").equals("kirin9000e", ignoreCase = true)
        if (!maleoon && !kirin9000e(hardware) && !kirin9000e(soc)) return custom
        if (Params.parse(custom).any { (key, _) -> key == DISABLE_DDGR || key == GPU_API }) return custom
        return "$DISABLE_DDGR=1\n$custom"
    }

    fun environment(soc: String, mali: Boolean, adrenoHint: () -> Int): Map<String, String> = when {
        // On Tensor G3 and G4 (Mali-G715, kbase 1.38) only the first stream in a group runs.
        // Give each subqueue its own group or vkCreateDevice times out on the second one.
        mali && (soc == "Tensor G3" || soc == "Tensor G4") -> mapOf("PANVK_KBASE_TILER_IR" to "0")
        adrenoHint() == 1 -> mapOf("FD_DEV_FEATURES" to "enable_tp_ubwc_flag_hint=1")
        else -> emptyMap()
    }
}
