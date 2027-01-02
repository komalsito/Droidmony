#!/usr/bin/env python3
"""Reads run/gpu.N (runtime/gpulog.cc): what render_service had given a HUAWEI GPU when that reported an error.

    python3 tools/gpulog.py gpu.0            the pieces, the queue, and the commands around the one that failed
    python3 tools/gpulog.py gpu.0 ADDRESS [LENGTH]   the memory there
"""
import struct, sys

class Log:
    def __init__(s, path):
        d = open(path, 'rb').read()
        magic, s.queue, s.attempt, s.pid = struct.unpack_from('<4Q', d, 0)
        assert magic == 0x31475550474d5348, 'not a recording'
        s.pieces, s.maps, s.pages = [], [], {}
        at = 32
        while at + 32 <= len(d):
            a, n, more, what, kind = struct.unpack_from('<3Q2I', d, at); at += 32
            if what == 1: s.pieces.append((a, n, more, kind & 0xff, bool(kind & 0x100)))
            elif what == 2: s.maps.append((a, n, more))
            elif what == 3:
                if at + 4096 > len(d): break
                s.pages[a] = d[at:at + 4096]; at += 4096
    def read(s, a, n):
        b = b''
        while len(b) < n:
            p = s.pages.get((a + len(b)) & ~4095, bytes(4096)); o = (a + len(b)) & 4095
            b += p[o:o + n - len(b)]
        return b
    def where(s, a):
        """Which piece or mapping an address is in: (start, length, what, given back)."""
        hit = [(x, n, '%d/%x' % (k, at), gone) for x, n, at, k, gone in s.pieces if x <= a < x + n]
        hit.sort(key=lambda h: h[3])
        if hit: return hit[0]
        for x, n, off in s.maps:
            if x <= a < x + n and n < 1 << 32: return x, n, 'mapping %x' % off, False
        return None

def words(b, at):
    for i in range(0, len(b), 32):
        w = struct.unpack('<8I', b[i:i + 32])
        if any(w): print('  %x  %s' % (at + i, ' '.join('%08x' % x for x in w)))

def main():
    l = Log(sys.argv[1])
    if len(sys.argv) > 2:
        a = int(sys.argv[2], 16); print(l.where(a)); words(l.read(a, int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x100), a); return
    print('render_service %d, attempt %d, queue %d; %d pieces, %d mappings, %d KB of memory' % (l.pid, l.attempt, l.queue, len(l.pieces), len(l.maps), len(l.pages) * 4))
    for a, n, at, k, gone in l.pieces: print('  %x +%x kind %d attributes %x%s' % (a, n, k, at, ' given back' if gone else ''))
    # the software's side of a queue: 0 the hardware's side, 8 the entries, 10 how many, 14 written up to, 18 done up to
    for a, n, off in l.maps:
        if n != 4096: continue
        hw, ent, num, put, get = struct.unpack('<2Q3I', l.read(a, 28))
        if num != 4096 or not hw or not ent: continue
        print('queue at %x: entries %x, written up to %d, done up to %d' % (a, ent, put, get))
        for i in range(get - 4, max(get + 4, put) + 1):
            e = l.read(ent + 32 * (i % num), 32)
            if any(e): print('%s %5d  %s' % ('->' if i == get else '  ', i, ' '.join('%08x' % x for x in struct.unpack('<8I', e))))
        hwmap = [m for m in l.maps if m[2] == hw or m[0] == hw]
        if hwmap: print('the hardware\'s side, %x:' % hw); words(l.read(hwmap[0][0], min(hwmap[0][1], 0xc000)), hwmap[0][0])

if __name__ == '__main__': main()
