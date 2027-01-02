package droidmony

import java.io.File
import java.io.IOException
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/**
 * HUAWEI's Maleoon GPUs come in families that do not run each other's programs, and a firmware has the driver for the family of its own machine only: the MateBook Pro's is "v210",
 * while a Maleoon 920 (Kirin 9020 and T92) says it is a "v300". The drivers are not all named like the GPU, so for a driver out of the firmware of a machine with the same GPU it is that firmware's list that counts, and MARK says so. On such a device the container draws with the driver of the firmware (Firmware.overlay, `nativeHvgr`), so it has to be the right one.
 * Where it is not, it is taken out of another firmware, or another container: the Vulkan driver, what stands beside it for OpenGL ES and OpenCL, and the libraries they need that are not there yet.
 */
object Maleoon {
    private const val ICD = "vendor/etc/vulkan/icd.d"
    /** In the container: the family its driver is right for, as a number, where the driver's name says another or nothing. The runtime reads it too (sys.cc). */
    const val MARK = "vendor/etc/msh_gpu"
    private val path = Regex("\"library_path\"\\s*:\\s*\"([^\"]+)\"")
    private val driver = Regex("vulkan\\.hvgr_(v\\d+)\\.so")
    /** Where HarmonyOS' loader finds libraries. The GPU's own are all in the vendor's folders. */
    private val vendor = listOf("vendor/lib64", "vendor/lib64/chipsetsdk", "vendor/lib64/chipset-sdk", "vendor/lib64/chipset-sdk-sp", "vendor/lib64/passthrough", "vendor/lib64/passthrough/indirect", "vendor/lib64/hw")
    private val folders = vendor + listOf("system/lib64", "system/lib64/ndk", "system/lib64/llndk", "system/lib64/chipset-sdk", "system/lib64/chipset-sdk-sp", "system/lib64/chipset-pub-sdk", "system/lib64/platformsdk", "chip_prod/lib64", "chip_prod/lib64/passthrough", "chip_prod/lib64/passthrough/indirect")

    /** The family, by what the GPU says it is (the first number of HVGR_IOCTL_VERSION): the architecture in the highest four bits, the model in bits 16 to 19. */
    fun family(id: Int): String? = when ((id ushr 28) to (id ushr 16 and 15)) { 1 to 0 -> "v200"; 1 to 1 -> "v210"; 2 to 0 -> "v300"; 2 to 1 -> "v310"; 2 to 2 -> "v350"; else -> null }
    /** The same by the driver Android itself has, where the GPU cannot be asked. */
    fun android(hw: File = File("/vendor/lib64/hw")): String? = drivers(hw).singleOrNull()?.takeIf { it in listOf("v200", "v210", "v300", "v310", "v350") }
    /** The names of Android's own drivers. Its folder may not be listed, but a file there can be asked for. */
    fun drivers(hw: File = File("/vendor/lib64/hw")): List<String> = (200..450).map { "v$it" }.filter { File(hw, "vulkan.hvgr_$it.so").exists() }

    /**
     * Android's own driver on this device, and what it needs from beside it: for comparing what it asks of the kernel with what HarmonyOS' does, when that one cannot draw (Journal.pack). To be looked at only, and by whoever gets the logs.
     * The compiler for shaders is left out, it is large and says nothing about that. Also what was left out, or could not be read, and why.
     */
    fun own(vendor: File = File("/vendor/lib64"), most: Long = 64L shl 20): Pair<List<File>, List<String>> {
        val take = LinkedHashMap<String, File>(); val not = ArrayList<String>(); val seen = HashSet<String>(); var sum = 0L; val todo = ArrayDeque(drivers(File(vendor, "hw")).map { "vulkan.hvgr_$it.so" })
        while (todo.isNotEmpty()) { val n = todo.removeFirst(); if (!seen.add(n)) continue; val f = listOf("hw", "egl", "").map { File(vendor, it).resolve(n) }.firstOrNull { it.exists() } ?: continue // Android's, not the vendor's
            val size = f.length(); if ("bisheng" in n.lowercase() || sum + size > most) { not += "$f: left out, $size bytes"; continue }
            try { todo += needed(f); take[n] = f; sum += size } catch (e: IOException) { not += "$f: ${e.message}" } }
        return take.values.toList() to not
    }

    /** The families a system has a driver for. */
    fun of(root: File): Set<String> = vendor.flatMap { File(root, it).list()?.toList() ?: emptyList() }.mapNotNull { driver.matchEntire(it)?.groupValues?.get(1) }.toSet()

    /** Whether the system in `root` has a driver for the family: by its name, or because it was marked. */
    fun fits(root: File, family: String) = family in of(root) || File(root, MARK).let { it.isFile && "v" + it.readText().trim() == family }
    /** Says that the driver of this system is right for the family: its firmware is that of a machine with such a GPU. */
    fun mark(root: File, family: String) { if (!fits(root, family)) File(root, MARK).writeText(family.removePrefix("v") + "\n") }
    /** The drivers a system's list names: the entry, and the name of the driver's file. Droidmony's own are not meant. */
    private fun listed(root: File) = names(File(root, ICD)).filter { it.endsWith(".json") }.mapNotNull { n -> path.find(File(root, "$ICD/$n").readText())?.let { n to it.groupValues[1].substringAfterLast('/') } }.filter { (_, f) -> f != "vulkan.tu.so" && !f.startsWith("vulkan.mali") }

    /** The firmware a family's driver can be taken from: that of a machine with such a GPU. Only those are named of which that is known. */
    fun donor(family: String): Offer? = when (family) { "v200" -> "pura70-7.0.0.130"; "v210" -> "matebook-7.0.0.105"; "v300" -> "pura80-7.0.0.111"; else -> null }?.let { id -> Firmware.offers.firstOrNull { it.id == id } }

    /** Belongs to the GPU, and so always comes from the same firmware as the driver. */
    private fun own(name: String, version: String?) = "hvgr" in name && "_v" !in name || version != null && Regex("[_.]$version(?=[._]|$)").containsMatchIn(name) || listOf("libEGL_impl", "libGLESv", "libOpenCL_impl", "libgralloc_priv").any { name.startsWith(it) }
    private fun there(f: File) = f.isFile || Files.isSymbolicLink(f.toPath())
    private fun names(dir: File) = dir.list()?.sorted() ?: emptyList()
    /** Folders by these names that are there and are no links to one another (chipset-sdk may be one to chipsetsdk): each library then has one path. */
    private fun real(root: File, l: List<String>) = l.filter { File(root, it).isDirectory && !Files.isSymbolicLink(File(root, it).toPath()) }

    /** Takes what is needed out of the vendor's image: `unpack` gets a folder of it ("": all) and says "" or what went wrong. Only EROFS can be taken by the folder, of ext4 it is everything. */
    fun fetch(unpack: (String) -> String): String { for (x in listOf("lib64", "etc")) { val e = unpack(x); if (e.startsWith("no folder")) return unpack(""); if (e.isNotEmpty()) return "$x: $e" }; return "" }

    /** What a system has for its GPU, by name: for the log, when the driver was not found where it was looked for. */
    fun seen(root: File): List<String> = listOf("vendor/lib64", "vendor/etc", "chip_prod/lib64").flatMap { d -> File(root, d).walk().filter { f -> val n = f.name.lowercase(); listOf("hvgr", "vulkan", "maleoon", "bisheng", "gralloc", "egl", "gles").any { it in n } }.map { it.relativeTo(root).invariantSeparatorsPath } }.sorted().take(120)

    /** `files`: what was brought, by path; `missing`: libraries the driver names that neither system has. */
    class Graft(val files: List<String>, val missing: List<String>)

    /**
     * What has to come along from the system `from` for `family`, if it is to work in the system `to`; `kept`: files of `to` that are Droidmony's own and stay.
     * `from` is a system of a machine with this GPU: the driver named after the family, or else the only one its list has.
     */
    fun plan(from: File, to: File, family: String, kept: Set<String> = emptySet()): Graft {
        val vendor = real(from, vendor); val folders = real(from, folders)
        val all = listed(from).ifEmpty { throw IOException("no GPU driver in that firmware's list") }; val kinds = all.map { it.second }.distinct()
        val lib = kinds.firstOrNull { "hvgr_$family." in it } ?: kinds.singleOrNull() ?: throw IOException("several GPU drivers, and none for $family: ${kinds.joinToString()}"); val version = Regex("_(v\\d+)").find(lib)?.groupValues?.get(1)
        val main = vendor.map { "$it/$lib" }.firstOrNull { there(File(from, it)) } ?: throw IOException("no $lib in that firmware")
        val lists = all.filter { it.second == lib }.map { it.first }
        val take = LinkedHashSet<String>(); val todo = ArrayDeque<String>(); val missing = LinkedHashSet<String>()
        fun want(p: String) { if (p !in kept && take.add(p)) todo += p }
        for (n in lists) want("$ICD/$n"); want(main)
        for (d in vendor) for (n in names(File(from, d))) if (own(n, version) && there(File(from, "$d/$n"))) want("$d/$n")
        // settings that are the GPU's by their name
        File(from, "vendor/etc").walk().filter { ("hvgr" in it.name || "maleoon" in it.name.lowercase()) && it.isFile }.map { it.relativeTo(from).invariantSeparatorsPath }.sorted().forEach { want(it) }
        while (todo.isNotEmpty()) { val p = todo.removeFirst(); val f = File(from, p).toPath()
            if (Files.isSymbolicLink(f)) { val t = f.parent.resolve(Files.readSymbolicLink(f)).normalize(); if (!t.startsWith(from.toPath().normalize()) || !there(t.toFile())) continue
                val q = from.toPath().normalize().relativize(t).toString(); if (!there(File(to, q)) || own(t.fileName.toString(), version)) want(q); continue }
            for (n in needed(f.toFile())) { if (take.any { it.substringAfterLast('/') == n }) continue
                val at = folders.firstOrNull { there(File(from, "$it/$n")) }; val has = Maleoon.folders.any { there(File(to, "$it/$n")) }
                if (at != null && (!has || own(n, version))) want("$at/$n") else if (!has) missing += n } }
        return Graft(take.toList(), missing.filter { !it.startsWith("ld-musl") && it != "libc.so" })
    }

    /**
     * Brings the driver for `family` from the system `from` into the container `box`. What was in those places, and the entries of other families' drivers, go to `driver.was`: HarmonyOS loads every driver it finds in the list.
     * Everything is laid beside first, so that a full disk leaves the container as it was; broken off later, doing it again gets it right.
     */
    fun graft(from: File, box: File, family: String): Graft {
        val root = File(box, "root"); val next = File(box, "driver.next"); val was = File(box, "driver.was"); val list = File(box, "driver")
        val brought = if (list.isFile) list.readLines().drop(1).toSet() else emptySet()
        val laid = File(box, "laid").let { if (it.isFile) it.readLines().filter { x -> x.isNotEmpty() }.toSet() else emptySet() }
        val g = plan(from, root, family, laid); next.deleteRecursively()
        try {
            for (p in g.files) { val n = File(next, p); n.parentFile.mkdirs(); Files.copy(File(from, p).toPath(), n.toPath(), StandardCopyOption.COPY_ATTRIBUTES, java.nio.file.LinkOption.NOFOLLOW_LINKS) }
            // a folder may be a link to another one of the same system, but not lead out of it
            val top = root.toPath().toRealPath()
            fun place(p: String): File { var f = top; for (x in p.split('/').dropLast(1)) { f = f.resolve(x); if (Files.isSymbolicLink(f)) { f = try { f.toRealPath() } catch (e: IOException) { throw IOException("a link that leads nowhere: $p") }; if (!f.startsWith(top)) throw IOException("a link on the way: $p") } }; return f.resolve(p.substringAfterLast('/')).toFile() }
            fun away(p: String) { val f = place(p); val o = File(was, p); if (!there(f)) return; if (p in brought || there(o)) { Files.delete(f.toPath()); return }; o.parentFile.mkdirs(); Files.move(f.toPath(), o.toPath()) }
            fun note(l: Collection<String>) = list.writeText((listOf(family) + (brought + l).sorted()).joinToString("\n"))
            note(g.files.filter { !there(place(it)) }) // where the firmware has nothing of its own: should this be broken off, they are not taken for the firmware's
            for (n in names(File(root, ICD))) if (n.endsWith(".json") && "$ICD/$n" !in g.files) away("$ICD/$n")
            for (p in g.files) { away(p); val f = place(p); f.parentFile.mkdirs(); Files.move(File(next, p).toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING) }
            val mark = place(MARK); mark.writeText(family.removePrefix("v") + "\n"); note(g.files + MARK)
        } finally { next.deleteRecursively() }
        return g
    }

    /** The libraries a program of 64 bits says it needs (DT_NEEDED); none for anything else. */
    fun needed(f: File): List<String> = RandomAccessFile(f, "r").use { r ->
        fun at(p: Long, n: Long): ByteBuffer { if (p < 0 || n < 0 || n > 1 shl 20 || p > r.length() - n) throw IOException("${f.name}: damaged"); val b = ByteArray(n.toInt()); r.seek(p); r.readFully(b); return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN) }
        if (r.length() < 64) return emptyList(); val h = at(0, 64); if (h.getInt(0) != 0x464c457f || h.get(4).toInt() != 2) return emptyList()
        val n = h.getShort(56).toInt() and 0xffff; val t = at(h.getLong(32), n * 56L); fun parts(type: Int) = (0 until n).map { it * 56 }.filter { t.getInt(it) == type }
        val load = parts(1); fun place(v: Long) = load.firstOrNull { v >= t.getLong(it + 16) && v < t.getLong(it + 16) + t.getLong(it + 32) }?.let { v - t.getLong(it + 16) + t.getLong(it + 8) } ?: throw IOException("${f.name}: damaged")
        val dyn = parts(2).firstOrNull() ?: return emptyList(); val size = t.getLong(dyn + 32); val d = at(t.getLong(dyn + 8), size)
        val all = (0 until (size / 16).toInt()).map { d.getLong(it * 16) to d.getLong(it * 16 + 8) }.takeWhile { it.first != 0L }; val text = all.firstOrNull { it.first == 5L }?.second ?: return emptyList(); val names = place(text)
        all.filter { it.first == 1L }.map { (_, o) -> val b = at(names + o, minOf(256L, r.length() - names - o)); var k = 0; while (k < b.limit() && b.get(k).toInt() != 0) k++; String(b.array(), 0, k) }
    }
}
