package droidmony

/** The fingers on a trackpad as a kernel tells of them (multitouch protocol B): a slot for each, its number, its place; and how many there are, which for a trackpad is a button of its own.
    HarmonyOS makes the pointer, scrolling and its gestures out of that (its libinput), as on a computer of its own. */
class Trackpad {
    private val id = IntArray(SLOTS) { NONE }; private val px = IntArray(SLOTS); private val py = IntArray(SLOTS)
    private var track = 0; private var count = 0; private var sx = -1; private var sy = -1; private var pressed = false

    /** The first [n] fingers: Android's numbers for them, their places, and whether the pad is pressed down. Back comes what to tell: type, code and value of each event, nothing if all is as before. */
    fun see(ids: IntArray, x: IntArray, y: IntArray, n: Int, press: Boolean): IntArray {
        val out = ArrayList<Int>(); fun say(type: Int, code: Int, v: Int) { out += type; out += code; out += v }
        for (s in 0 until SLOTS) if (id[s] != NONE && (0 until n).none { ids[it] == id[s] }) { id[s] = NONE; say(ABS, SLOT, s); say(ABS, NUMBER, -1) }
        for (i in 0 until n) {
            var s = id.indexOf(ids[i]); val new = s < 0; if (new) { s = id.indexOf(NONE); if (s < 0) continue } // more fingers than a hand has
            if (!new && px[s] == x[i] && py[s] == y[i]) continue
            say(ABS, SLOT, s); if (new) { id[s] = ids[i]; track = track + 1 and 0xffff; say(ABS, NUMBER, track) }
            if (new || px[s] != x[i]) say(ABS, X, x[i]); if (new || py[s] != y[i]) say(ABS, Y, y[i]); px[s] = x[i]; py[s] = y[i]
        }
        val now = id.count { it != NONE }; val first = id.indexOfFirst { it != NONE }
        if (now != count) { if ((now > 0) != (count > 0)) say(KEY, TOUCH, if (now > 0) 1 else 0); if (count > 0) say(KEY, TOOL[count], 0); if (now > 0) say(KEY, TOOL[now], 1); count = now }
        if (press != pressed) { say(KEY, LEFT, if (press) 1 else 0); pressed = press }
        if (first >= 0) { if (px[first] != sx) { sx = px[first]; say(ABS, 0, sx) }; if (py[first] != sy) { sy = py[first]; say(ABS, 1, sy) } } // for programs that know one finger only
        return out.toIntArray()
    }

    /** All fingers are gone. */
    fun gone() = see(NOBODY, NOBODY, NOBODY, 0, false)

    companion object {
        const val SLOTS = 5
        /** How the kernel describes it: a pad that is one large button; runtime/dev.cc says the same. */
        const val WHAT = "PROP=5\nEV=b\nKEY=e520 10000 0 0 0 0\nABS=260800000000003\n"
        private const val NONE = -1; private const val KEY = 1; private const val ABS = 3; private const val SLOT = 0x2f; private const val X = 0x35; private const val Y = 0x36; private const val NUMBER = 0x39
        private const val LEFT = 0x110; private const val TOUCH = 0x14a; private val TOOL = intArrayOf(0, 0x145, 0x14d, 0x14e, 0x14f, 0x148); private val NOBODY = IntArray(0)

        /** "greatest x, greatest y, dots a millimetre of each", as runtime/dev.cc reads it. Without dots a millimetre it is taken for 110 mm wide, like that of a keyboard for a tablet: how far a finger has to go depends on it. */
        fun size(x: Float, y: Float, dx: Float, dy: Float): String {
            val w = maxOf(1, x.toInt()); val h = maxOf(1, y.toInt()); val rx = if (dx >= 1) dx.toInt() else maxOf(1, w / 110); return "$w $h $rx ${if (dy >= 1) dy.toInt() else rx}"
        }
    }
}

/** Where Android does not tell of the fingers: two of them that move together come as one that is put down and pulled, without a button. That is scrolling; put down and up at the same place it is a click. */
class Strokes(private val dot: Float) {
    private var x0 = 0f; private var y0 = 0f; private var lx = 0f; private var ly = 0f; private var going = false; private var moved = false; private var restX = 0f; private var restY = 0f
    /** What the wheel has turned since the last time: 120 a notch. */
    var wheel = 0; private set
    var wide = 0; private set
    fun down(x: Float, y: Float) { x0 = x; y0 = y; lx = x; ly = y; going = true; moved = false; restX = 0f; restY = 0f }
    fun move(x: Float, y: Float): Boolean {
        wheel = 0; wide = 0; if (!going) return false; if (!moved && maxOf(kotlin.math.abs(x - x0), kotlin.math.abs(y - y0)) < 4 * dot) return false
        moved = true; restY += (y - ly) * 120 / (NOTCH * dot); restX -= (x - lx) * 120 / (NOTCH * dot); lx = x; ly = y; wheel = restY.toInt(); wide = restX.toInt(); restY -= wheel; restX -= wide; return wheel != 0 || wide != 0
    }
    /** Whether it was a click. */
    fun up(): Boolean { val click = going && !moved; going = false; return click }
    val on get() = going
    private companion object { const val NOTCH = 40f }
}
