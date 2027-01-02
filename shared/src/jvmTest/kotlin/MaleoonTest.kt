package droidmony

import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import kotlin.test.*

class MaleoonTest {
    private val d = Files.createTempDirectory("maleoon").toFile()
    @AfterTest fun gone() { d.deleteRecursively() }
    private fun File.put(p: String, b: ByteArray) { val f = File(this, p); f.parentFile.mkdirs(); f.writeBytes(b) }
    private fun File.put(p: String, t: String) = put(p, t.toByteArray())
    private fun File.text(p: String) = File(this, p).let { if (it.isFile) it.readText() else null }

    /** As small as a library can be: one loaded part, the dynamic one, and the names it needs. `mark` tells two of the same name apart. */
    private fun library(vararg needs: String, mark: String = ""): ByteArray {
        val names = ByteArrayOutputStream().apply { write(0) }; val at = needs.map { n -> names.size().toLong().also { names.write(n.toByteArray()); names.write(0) } }; names.write(mark.toByteArray())
        val text = 64 + 2 * 56L; val dyn = text + (names.size() + 15 and 15.inv()); val entries = at.map { 1L to it } + listOf(5L to 0x1000 + text, 0L to 0L); val size = dyn + entries.size * 16
        val b = ByteBuffer.allocate(size.toInt()).order(ByteOrder.LITTLE_ENDIAN); b.putInt(0, 0x464c457f); b.put(4, 2); b.put(5, 1); b.putLong(32, 64); b.putShort(54, 56); b.putShort(56, 2)
        fun part(o: Int, type: Int, from: Long, n: Long) { b.putInt(o, type); b.putLong(o + 8, from); b.putLong(o + 16, 0x1000 + from); b.putLong(o + 32, n); b.putLong(o + 40, n) }
        part(64, 1, 0, size); part(120, 2, dyn, entries.size * 16L); b.position(text.toInt()); b.put(names.toByteArray()); b.position(dyn.toInt()); entries.forEach { b.putLong(it.first); b.putLong(it.second) }; return b.array() }
    private fun list(v: String) = """{"ICD":{"library_path":"/vendor/lib64/passthrough/vulkan.hvgr_$v.so","api_version":"1.3.275"}}"""
    private val lib = "vendor/lib64/passthrough"; private val icd = "vendor/etc/vulkan/icd.d"

    /** A computer with the driver of its own GPU, and what Droidmony has laid there. */
    private fun computer(id: String): File { val c = File(d, id); val r = File(c, "root")
        r.put("$icd/vulkan_driver_v210.json", list("v210")); r.put("$lib/vulkan.hvgr_v210.so", library("libhvgr_v210.so", "libgralloc_priv.z.so")); r.put("$lib/libhvgr_v210.so", library("libc.so")); r.put("$lib/libEGL_impl.so", library("libhvgr_v210.so", mark = "computer")); r.put("$lib/libgralloc_priv.z.so", library("libdisplay_buffer_vdi_impl.z.so", mark = "computer"))
        r.put("$lib/indirect/libdisplay_buffer_vdi_impl.z.so", "Droidmony's"); r.put("system/lib64/libhilog.so", "the computer's"); r.put("system/lib64/libshared.so", "the computer's"); c.put("laid", "$lib/indirect/libdisplay_buffer_vdi_impl.z.so\nvendor/etc/fstab\n"); return c }
    private fun phone(id: String = "phone"): File { val r = File(d, id)
        r.put("$icd/vulkan_driver_v300.json", list("v300")); r.put("$lib/vulkan.hvgr_v300.so", library("libhvgr_v300.so", "libbishenggpucompiler_v300.so.15", "libgralloc_priv.z.so", "libhilog.so", "libnowhere.so", "libc.so")); r.put("$lib/libhvgr_v300.so", library("libshared.so", "libonlyhere.z.so"))
        r.put("$lib/indirect/libbishenggpucompiler_v300.so.15", library("libc.so")); r.put("$lib/libEGL_impl.so", library("libhvgr_v300.so", mark = "phone")); r.put("$lib/libgralloc_priv.z.so", library("libdisplay_buffer_vdi_impl.z.so", mark = "phone")); r.put("$lib/indirect/libdisplay_buffer_vdi_impl.z.so", "the phone's"); r.put("vendor/lib64/chipsetsdk/libonlyhere.z.so", library("libdeeper.so")); r.put("vendor/lib64/libdeeper.so", library()); r.put("vendor/lib64/libcamera.so", library("libc.so"))
        r.put("system/lib64/libhilog.so", "the phone's"); r.put("vendor/lib64/libshared.so", "the phone's"); r.put("vendor/etc/graphic/hvgr_settings.cfg", "s"); r.put("vendor/etc/camera/x.cfg", "c"); return r }

    @Test fun families() {
        assertEquals(listOf("v200", "v210", "v300", "v350", null, null), listOf(0x10001000, 0x10011000, 0x20001000, 0x20021000, 0x10021000, 0).map { Maleoon.family(it) })
        assertEquals("v300", Maleoon.family(536875008)) // what Android's driver gives as the deviceID of a Maleoon 920
        val hw = File(d, "hw"); assertNull(Maleoon.android(hw)); hw.put("vulkan.hvgr_v300.so", ""); hw.put("vulkan.default.so", ""); assertEquals("v300", Maleoon.android(hw)); hw.put("vulkan.hvgr_v200.so", ""); assertNull(Maleoon.android(hw))
        assertEquals("Pura 80 Ultra", Maleoon.donor("v300")?.name); assertEquals("Pura 70 Pro+", Maleoon.donor("v200")?.name); assertNull(Maleoon.donor("v350")) }

    @Test fun names() { val f = File(d, "l.so"); f.writeBytes(library("a.so", "b.so.15")); assertEquals(listOf("a.so", "b.so.15"), Maleoon.needed(f)); f.writeText("no library"); assertEquals(emptyList(), Maleoon.needed(f)); f.writeBytes(library("a.so").copyOf(100)); assertFailsWith<IOException> { Maleoon.needed(f) } }

    @Test fun graft() { val c = computer("pc"); val r = File(c, "root"); val p = phone(); assertEquals(setOf("v210"), Maleoon.of(r)); assertEquals(setOf("v300"), Maleoon.of(p))
        val g = Maleoon.graft(p, c, "v300"); assertEquals(listOf("libnowhere.so"), g.missing); assertEquals(setOf("v210", "v300"), Maleoon.of(r))
        // the list names the right driver only, and the GPU's own libraries are those of the driver
        assertEquals(listOf("vulkan_driver_v300.json"), File(r, icd).list()!!.toList()); for (n in listOf("$lib/vulkan.hvgr_v300.so", "$lib/libhvgr_v300.so", "$lib/libEGL_impl.so", "$lib/libgralloc_priv.z.so", "$lib/indirect/libbishenggpucompiler_v300.so.15", "vendor/lib64/chipsetsdk/libonlyhere.z.so", "vendor/lib64/libdeeper.so", "vendor/etc/graphic/hvgr_settings.cfg")) assertContentEquals(File(p, n).readBytes(), File(r, n).readBytes(), n)
        // what the computer has of its own stays, and so does what is Droidmony's; the rest of the phone is not wanted
        assertEquals("the computer's", r.text("system/lib64/libhilog.so")); assertFalse(File(r, "vendor/lib64/libshared.so").exists()); assertEquals("Droidmony's", r.text("$lib/indirect/libdisplay_buffer_vdi_impl.z.so")); assertFalse(File(r, "vendor/lib64/libcamera.so").exists()); assertFalse(File(r, "vendor/etc/camera").exists())
        assertEquals(list("v210"), c.text("driver.was/$icd/vulkan_driver_v210.json")); assertTrue("computer" in c.text("driver.was/$lib/libEGL_impl.so")!!); assertFalse(File(c, "driver.next").exists())
        // once more, with a newer one: what is kept aside is still the computer's
        p.put("$lib/libEGL_impl.so", library(mark = "newer")); Maleoon.graft(p, c, "v300"); assertTrue("newer" in r.text("$lib/libEGL_impl.so")!!); assertTrue("computer" in c.text("driver.was/$lib/libEGL_impl.so")!!); assertFalse(File(c, "driver.was/$lib/libhvgr_v300.so").exists())
        // and a container that has been helped can help another
        val e = computer("pc2"); Maleoon.graft(r, e, "v300"); assertContentEquals(File(p, "$lib/vulkan.hvgr_v300.so").readBytes(), File(e, "root/$lib/vulkan.hvgr_v300.so").readBytes()) }

    @Test fun refused() { val c = computer("pc"); val r = File(c, "root"); val before = r.walk().filter { it.isFile }.map { it.path to it.readText() }.toSet()
        val hollow = phone("hollow"); File(hollow, "$lib/vulkan.hvgr_v300.so").delete(); assertFailsWith<IOException> { Maleoon.graft(hollow, c, "v300") }; val bare = phone("bare"); File(bare, icd).deleteRecursively(); assertFailsWith<IOException> { Maleoon.graft(bare, c, "v300") }
        val ours = phone("ours"); File(ours, icd).deleteRecursively(); ours.put("$icd/tu.json", """{"ICD":{"library_path":"/vendor/lib64/passthrough/vulkan.tu.so"}}"""); assertFailsWith<IOException> { Maleoon.graft(ours, c, "v300") } // Droidmony's own driver is none of HUAWEI's
        assertEquals(before, r.walk().filter { it.isFile }.map { it.path to it.readText() }.toSet()); assertFalse(File(c, "driver.was").exists())
        // a container that uses another one's system is left alone: that one has to be helped
        val other = File(d, "other"); File(other, "root/vendor").mkdirs(); Files.createSymbolicLink(File(other, "root/vendor/lib64").toPath(), File(r, "vendor/lib64").toPath()); assertFailsWith<IOException> { Maleoon.graft(phone(), other, "v300") }; assertEquals(before, r.walk().filter { it.isFile }.map { it.path to it.readText() }.toSet()) }

    /** HUAWEI does not name every driver like the GPU: the phone has the same GPU, so the one its list names is taken, and the container is marked. */
    @Test fun otherName() { val c = computer("pc"); val r = File(c, "root"); val p = File(d, "named"); p.put("$icd/vulkan_driver_v200.json", list("v200")); p.put("$lib/vulkan.hvgr_v200.so", library("libhvgr_v200.so")); p.put("$lib/libhvgr_v200.so", library("libc.so")); p.put("$lib/libOpenCL_impl.so", library("libmaleoon_v200.so")); p.put("$lib/libmaleoon_v200.so", library())
        assertFalse(Maleoon.fits(r, "v300")); assertFalse(Maleoon.fits(p, "v300")); assertTrue(Maleoon.fits(p, "v200")); val g = Maleoon.graft(p, c, "v300"); assertEquals(emptyList(), g.missing)
        for (n in listOf("$lib/vulkan.hvgr_v200.so", "$lib/libhvgr_v200.so", "$lib/libOpenCL_impl.so", "$lib/libmaleoon_v200.so", "$icd/vulkan_driver_v200.json")) assertTrue(File(r, n).isFile, n); assertEquals(listOf("vulkan_driver_v200.json"), File(r, icd).list()!!.toList())
        assertTrue(Maleoon.fits(r, "v300")); assertFalse(Maleoon.fits(r, "v350")); assertEquals("300\n", r.text(Maleoon.MARK)); Maleoon.graft(p, c, "v300"); assertFalse(File(c, "driver.was/${Maleoon.MARK}").exists())
        p.put("$icd/second.json", list("v210")); val e = computer("pc2"); assertTrue("v200" in assertFailsWith<IOException> { Maleoon.graft(p, e, "v300") }.message!!); assertFalse(Maleoon.fits(File(e, "root"), "v300"))
        p.put("$icd/third.json", list("v300")); p.put("$lib/vulkan.hvgr_v300.so", library()); assertTrue("$lib/vulkan.hvgr_v300.so" in Maleoon.graft(p, e, "v300").files) }
    @Test fun marked() { val r = phone(); Maleoon.mark(r, "v300"); assertFalse(File(r, Maleoon.MARK).exists()); Maleoon.mark(r, "v310"); assertTrue(Maleoon.fits(r, "v310")); assertEquals(listOf("v300"), File(d, "hw").let { it.put("vulkan.hvgr_v300.so", ""); Maleoon.drivers(it) }) }

    /** One folder of libraries can be another name of the next, in the phone as in the computer: each library comes once, and to where it really is. */
    @Test fun own() { val v = File(d, "android"); v.put("hw/vulkan.hvgr_v300.so", library("libhvgr_v300.so", "libc.so")); v.put("libhvgr_v300.so", library("libGLES_hvgr.so", "libbishengc.so", "vulkan.hvgr_v300.so", "libbig.so")); v.put("egl/libGLES_hvgr.so", "no library"); v.put("libbishengc.so", library()); v.put("libbig.so", ByteArray(70_000)); v.put("libother.so", library())
        val (f, not) = Maleoon.own(v, 60_000); assertEquals(listOf("vulkan.hvgr_v300.so", "libhvgr_v300.so", "libGLES_hvgr.so"), f.map { it.name }); assertEquals(2, not.size); assertTrue(not.any { "libbishengc" in it } && not.any { "libbig" in it }); assertEquals(0, Maleoon.own(File(d, "nothing")).first.size) }
    @Test fun linkedFolders() { val c = computer("pc"); val r = File(c, "root"); val p = phone(); for (x in listOf(r, p)) { File(x, "vendor/lib64/chipsetsdk").mkdirs(); Files.createSymbolicLink(File(x, "vendor/lib64/chipset-sdk").toPath(), File("chipsetsdk").toPath()) }
        File(r, "vendor/etc/vulkan").renameTo(File(r, "vendor/etc/vk")); Files.createSymbolicLink(File(r, "vendor/etc/vulkan").toPath(), File("vk").toPath())
        val g = Maleoon.graft(p, c, "v300"); assertTrue("vendor/lib64/chipsetsdk/libonlyhere.z.so" in g.files); assertTrue(g.files.none { "chipset-sdk/" in it }); assertTrue(File(r, "vendor/lib64/chipsetsdk/libonlyhere.z.so").isFile)
        assertEquals(listOf("vulkan_driver_v300.json"), File(r, "vendor/etc/vk/icd.d").list()!!.toList()); assertTrue(Files.isSymbolicLink(File(r, "vendor/etc/vulkan").toPath())) }

    @Test fun fetch() { fun asked(answer: (String) -> String): Pair<String, List<String>> { val l = ArrayList<String>(); return Maleoon.fetch { l += it; answer(it) } to l }
        assertEquals("" to listOf("lib64", "etc"), asked { "" }); assertEquals("" to listOf("lib64", ""), asked { if (it.isEmpty()) "" else "no folder $it" }); assertEquals("etc: a damaged piece" to listOf("lib64", "etc"), asked { if (it == "etc") "a damaged piece" else "" }); assertEquals("no space" to listOf("lib64", ""), asked { if (it.isEmpty()) "no space" else "no folder $it" })
        assertTrue("vendor/lib64/passthrough/vulkan.hvgr_v300.so" in Maleoon.seen(phone())) }

    /** Of a package only the vendor's part is taken, and what comes after it is never asked for. */
    @Test fun onlyTheVendor() { val x = java.util.Random(7); fun some(n: Int): ByteArray { val b = ByteArray(n); x.nextBytes(b); return b }; val files = listOf("/system" to some(300_000), "/vendor" to some(200_000), "/chip_prod" to some(20_000), "/sys_prod" to some(6_000_000))
        val head = ByteBuffer.allocate(66_000).order(ByteOrder.LITTLE_ENDIAN); head.putShort(5); head.putShort((files.size * 87).toShort()); files.forEachIndexed { i, (n, b) -> val o = 4 + i * 87; head.position(o); head.put(n.toByteArray()); head.putLong(o + 47, b.size.toLong()); head.position(o + 55); head.put(java.security.MessageDigest.getInstance("SHA-256").digest(b)) }
        val whole = files.fold(head.array()) { a, f -> a + f.second }; val z = java.util.zip.Deflater(1, true); z.setInput(whole); z.finish(); val packed = ByteArray(whole.size + 100_000).let { it.copyOf(z.deflate(it)) }; var most = 0L
        val source = object : Source { override val size = packed.size.toLong(); override fun open(at: Long) = object : java.io.InputStream() { var p = at.toInt(); override fun read() = throw IOException(); override fun read(b: ByteArray, o: Int, n: Int): Int { val k = minOf(n, packed.size - p); if (k <= 0) return -1; System.arraycopy(packed, p, b, o, k); p += k; most = maxOf(most, p.toLong()); return k } }; override fun close() { } }
        val got = ArrayList<String>(); var told = 0L; Firmware.unpack(source, Pack("m", "c", 0, packed.size.toLong(), whole.size.toLong()), d, { }, listOf("vendor"), { told = it }) { n, f -> got += n; assertContentEquals(files[1].second, f.readBytes()); f.delete() }
        assertEquals(listOf("vendor"), got); assertEquals(200_000L, told); assertTrue(most < packed.size - 4_000_000, "read $most of ${packed.size}") }

    @Test fun links() { val c = computer("pc"); val p = phone(); File(p, "$lib/libGLESv2_impl.so").let { Files.createSymbolicLink(it.toPath(), File("libGLES_real_v300.so").toPath()) }; p.put("$lib/libGLES_real_v300.so", library())
        Maleoon.graft(p, c, "v300"); val f = File(c, "root/$lib/libGLESv2_impl.so").toPath(); assertTrue(Files.isSymbolicLink(f)); assertTrue(Files.exists(f)) }
}
