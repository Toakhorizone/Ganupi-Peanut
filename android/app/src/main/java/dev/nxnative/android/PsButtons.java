package dev.nxnative.android;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.TreeMap;

/**
 * GANUPI: Settings › Controls › Button icons in games, PlayStation. Many games draw the face buttons in their text from the console's extension font
 * (shared-font type 5: dm/host/hle_sdk16.c), at private-use code points (U+E0A0..E0A3 and U+E0E0..E0E3 = A, B, X, Y). This puts the PlayStation symbols of
 * ps_buttons.ttf (dm/tools/make_ext_font.py build_ps: drawn there, no Sony art) in place of those four glyphs, each scaled into the box of the glyph it replaces,
 * and returns the whole font again, so every other icon of the font (the firmware's when Setup put it there, else the stand-in) stays as it was. The firmware's
 * font is read and written on the phone only. A font it cannot change (no glyf table, a composite glyph in the way) gives null: the game then gets the font as is.
 * Plain Java: PsButtonsJvmTest.
 */
final class PsButtons {
    private PsButtons() {}

    static final String ASSET = "fonts/ps_buttons.ttf";
    static final String CROSS = "cross", CIRCLE = "circle", SQUARE = "square", TRIANGLE = "triangle";
    private static final Map<String, Integer> PS_CODE = Map.of(CROSS, 0x2715, CIRCLE, 0x25CB, SQUARE, 0x25A1, TRIANGLE, 0x25B3);

    /**
     * The symbol each Switch button wears. crossIsA: ✕ is A (A at the bottom, as the Controls set-up's "A is the bottom button": B ○, X □, Y △);
     * else by position on the pad (A right ○, B bottom ✕, X top △, Y left □)
     */
    static String[] symbols(boolean crossIsA) {
        return crossIsA ? new String[] {CROSS, CIRCLE, SQUARE, TRIANGLE} : new String[] {CIRCLE, CROSS, TRIANGLE, SQUARE};
    }

    /** The extension font with the symbols of ps (ps_buttons.ttf) on A, B, X and Y; null when the font cannot be changed */
    static byte[] apply(byte[] font, byte[] ps, boolean crossIsA) {
        try {
            Font f = new Font(font), p = new Font(ps);
            String[] sym = symbols(crossIsA);
            Map<Integer, byte[]> repl = new TreeMap<>();
            Map<Integer, Integer> lsb = new TreeMap<>();
            int maxPts = 0, maxCont = 0;
            for (int b = 0; b < 4; b++) {
                Simple src = Simple.read(p.glyph(p.gid(PS_CODE.get(sym[b]))));
                if (src == null) return null;
                for (int base : new int[] {0xE0A0, 0xE0E0}) {
                    int gid = f.gid(base + b);
                    if (gid <= 0 || repl.containsKey(gid)) continue;
                    int[] box = f.box(gid);
                    Simple g = src.fit(box[0], box[1], box[2], box[3]);
                    repl.put(gid, g.write()); lsb.put(gid, g.xMin);
                    maxPts = Math.max(maxPts, g.points()); maxCont = Math.max(maxCont, g.contours());
                }
            }
            if (repl.isEmpty()) return null;
            return f.rebuild(repl, lsb, maxPts, maxCont);
        } catch (RuntimeException e) {   // a font laid out other than this reads it: the game keeps the font as it is
            return null;
        }
    }

    /** A TrueType font's tables, enough to find and swap glyphs */
    static final class Font {
        final byte[] b;
        final Map<String, int[]> tables = new LinkedHashMap<>();   // tag → {offset, length}
        final int em, numGlyphs, numHMetrics; final boolean longLoca;

        Font(byte[] b) {
            this.b = b;
            ByteBuffer bb = buf();
            int n = bb.getShort(4) & 0xffff;
            for (int i = 0; i < n; i++) {
                int r = 12 + 16 * i;
                tables.put(new String(b, r, 4, StandardCharsets.ISO_8859_1), new int[] {bb.getInt(r + 8), bb.getInt(r + 12)});
            }
            for (String t : new String[] {"head", "maxp", "hhea", "hmtx", "loca", "glyf", "cmap"}) if (!tables.containsKey(t)) throw new IllegalArgumentException("no " + t);
            em = bb.getShort(off("head") + 18) & 0xffff;
            longLoca = bb.getShort(off("head") + 50) != 0;
            numGlyphs = bb.getShort(off("maxp") + 4) & 0xffff;
            numHMetrics = bb.getShort(off("hhea") + 34) & 0xffff;
        }
        ByteBuffer buf() { return ByteBuffer.wrap(b); }
        int off(String t) { return tables.get(t)[0]; }

        int loca(int gid) {
            ByteBuffer bb = buf(); int l = off("loca");
            return longLoca ? bb.getInt(l + 4 * gid) : (bb.getShort(l + 2 * gid) & 0xffff) * 2;
        }
        byte[] glyph(int gid) {
            if (gid <= 0 || gid >= numGlyphs) return new byte[0];
            int s = loca(gid), e = loca(gid + 1), g = off("glyf");
            byte[] out = new byte[Math.max(0, e - s)];
            System.arraycopy(b, g + s, out, 0, out.length);
            return out;
        }
        int advance(int gid) { return buf().getShort(off("hmtx") + 4 * Math.min(gid, numHMetrics - 1)) & 0xffff; }

        /** The box a new glyph fills: the old glyph's, or for an empty one its advance by the em's ascent */
        int[] box(int gid) {
            byte[] g = glyph(gid);
            if (g.length >= 10) {
                ByteBuffer bb = ByteBuffer.wrap(g);
                return new int[] {bb.getShort(2), bb.getShort(4), bb.getShort(6), bb.getShort(8)};
            }
            int a = advance(gid);
            return new int[] {a / 20, -em / 10, a - a / 20, em * 8 / 10};
        }

        /** The glyph ID of a code point by the Unicode cmap (format 4 or 12); 0 for none */
        int gid(int cp) {
            ByteBuffer bb = buf(); int c = off("cmap"); int n = bb.getShort(c + 2) & 0xffff;
            int best = -1, bestFmt = 0;
            for (int i = 0; i < n; i++) {
                int pid = bb.getShort(c + 4 + 8 * i) & 0xffff, eid = bb.getShort(c + 6 + 8 * i) & 0xffff, so = c + bb.getInt(c + 8 + 8 * i);
                int fmt = bb.getShort(so) & 0xffff;
                boolean uni = pid == 0 || (pid == 3 && (eid == 1 || eid == 10));
                if (!uni || (fmt != 4 && fmt != 12)) continue;
                if (fmt == 12 || best < 0) { best = so; bestFmt = fmt; }
            }
            if (best < 0) return 0;
            if (bestFmt == 12) {
                int groups = bb.getInt(best + 12);
                for (int i = 0; i < groups; i++) {
                    int g = best + 16 + 12 * i, s = bb.getInt(g), e = bb.getInt(g + 4);
                    if (cp >= s && cp <= e) return bb.getInt(g + 8) + (cp - s);
                }
                return 0;
            }
            if (cp > 0xffff) return 0;
            int segX2 = bb.getShort(best + 6) & 0xffff, ends = best + 14, starts = ends + segX2 + 2, deltas = starts + segX2, ranges = deltas + segX2;
            for (int i = 0; i < segX2 / 2; i++) {
                int end = bb.getShort(ends + 2 * i) & 0xffff;
                if (cp > end) continue;
                int start = bb.getShort(starts + 2 * i) & 0xffff;
                if (cp < start) return 0;
                int delta = bb.getShort(deltas + 2 * i), ro = bb.getShort(ranges + 2 * i) & 0xffff;
                if (ro == 0) return (cp + delta) & 0xffff;
                int g = bb.getShort(ranges + 2 * i + ro + 2 * (cp - start)) & 0xffff;
                return g == 0 ? 0 : (g + delta) & 0xffff;
            }
            return 0;
        }

        /** The font with these glyphs replaced (long loca), maxp raised to fit them, their left side bearings set, the checksums made anew */
        byte[] rebuild(Map<Integer, byte[]> repl, Map<Integer, Integer> lsb, int maxPts, int maxCont) {
            ByteArrayOutputStream glyf = new ByteArrayOutputStream();
            ByteBuffer loca = ByteBuffer.allocate(4 * (numGlyphs + 1));
            for (int gid = 0; gid < numGlyphs; gid++) {
                loca.putInt(glyf.size());
                byte[] g = repl.containsKey(gid) ? repl.get(gid) : glyph(gid);
                glyf.write(g, 0, g.length);
                while (glyf.size() % 4 != 0) glyf.write(0);
            }
            loca.putInt(glyf.size());
            byte[] head = copy("head"), maxp = copy("maxp"), hmtx = copy("hmtx");
            ByteBuffer hb = ByteBuffer.wrap(head); hb.putShort(50, (short) 1); hb.putInt(8, 0);
            ByteBuffer mb = ByteBuffer.wrap(maxp);
            if (mb.getInt(0) == 0x00010000 && maxp.length >= 10) {
                mb.putShort(6, (short) Math.max(mb.getShort(6) & 0xffff, maxPts));
                mb.putShort(8, (short) Math.max(mb.getShort(8) & 0xffff, maxCont));
            }
            ByteBuffer xb = ByteBuffer.wrap(hmtx);
            for (Map.Entry<Integer, Integer> e : lsb.entrySet()) {
                int gid = e.getKey(), at = gid < numHMetrics ? 4 * gid + 2 : 4 * numHMetrics + 2 * (gid - numHMetrics);
                if (at + 2 <= hmtx.length) xb.putShort(at, (short) (int) e.getValue());
            }
            Map<String, byte[]> data = new TreeMap<>();
            for (String t : tables.keySet()) data.put(t, copy(t));
            data.put("glyf", glyf.toByteArray()); data.put("loca", loca.array()); data.put("head", head); data.put("maxp", maxp); data.put("hmtx", hmtx);

            int n = data.size(), pos = 12 + 16 * n, total = pos;
            for (byte[] d : data.values()) total += (d.length + 3) & ~3;
            ByteBuffer out = ByteBuffer.allocate(total);
            int entry = 1, sel = 0; while (entry * 2 <= n) { entry *= 2; sel++; }
            out.putInt(buf().getInt(0)).putShort((short) n).putShort((short) (entry * 16)).putShort((short) sel).putShort((short) (n * 16 - entry * 16));
            int headAt = 0;
            for (Map.Entry<String, byte[]> e : data.entrySet()) {
                byte[] d = e.getValue();
                out.put(e.getKey().getBytes(StandardCharsets.ISO_8859_1)).putInt(sum(d)).putInt(pos).putInt(d.length);
                if (e.getKey().equals("head")) headAt = pos;
                int keep = out.position(); out.position(pos); out.put(d); out.position(keep);
                pos += (d.length + 3) & ~3;
            }
            byte[] res = out.array();
            ByteBuffer.wrap(res).putInt(headAt + 8, (int) (0xB1B0AFBAL - (sum(res) & 0xffffffffL)));
            return res;
        }
        byte[] copy(String t) { int[] r = tables.get(t); byte[] o = new byte[r[1]]; System.arraycopy(b, r[0], o, 0, r[1]); return o; }
        static int sum(byte[] d) {
            long s = 0; ByteBuffer bb = ByteBuffer.wrap(d.length % 4 == 0 ? d : java.util.Arrays.copyOf(d, (d.length + 3) & ~3));
            while (bb.hasRemaining()) s += bb.getInt() & 0xffffffffL;
            return (int) s;
        }
    }

    /** A simple glyph's outline: contour ends, points, on-curve flags */
    static final class Simple {
        int[] ends, xs, ys; boolean[] on; int xMin, yMin, xMax, yMax;

        static Simple read(byte[] g) {
            if (g.length < 10) return null;
            ByteBuffer bb = ByteBuffer.wrap(g);
            int nc = bb.getShort(0); if (nc <= 0) return null;   // composite or empty
            Simple s = new Simple(); s.ends = new int[nc];
            bb.position(10);
            for (int i = 0; i < nc; i++) s.ends[i] = bb.getShort() & 0xffff;
            int np = s.ends[nc - 1] + 1, ins = bb.getShort() & 0xffff; bb.position(bb.position() + ins);
            int[] fl = new int[np];
            for (int i = 0; i < np; ) {
                int f = bb.get() & 0xff; fl[i++] = f;
                if ((f & 8) != 0) { int r = bb.get() & 0xff; while (r-- > 0 && i < np) fl[i++] = f; }
            }
            s.xs = new int[np]; s.ys = new int[np]; s.on = new boolean[np];
            int v = 0;
            for (int i = 0; i < np; i++) {
                int f = fl[i];
                if ((f & 2) != 0) { int d = bb.get() & 0xff; v += (f & 16) != 0 ? d : -d; } else if ((f & 16) == 0) v += bb.getShort();
                s.xs[i] = v; s.on[i] = (f & 1) != 0;
            }
            v = 0;
            for (int i = 0; i < np; i++) {
                int f = fl[i];
                if ((f & 4) != 0) { int d = bb.get() & 0xff; v += (f & 32) != 0 ? d : -d; } else if ((f & 32) == 0) v += bb.getShort();
                s.ys[i] = v;
            }
            s.bounds();
            return s;
        }
        void bounds() {
            xMin = yMin = Integer.MAX_VALUE; xMax = yMax = Integer.MIN_VALUE;
            for (int i = 0; i < xs.length; i++) { xMin = Math.min(xMin, xs[i]); xMax = Math.max(xMax, xs[i]); yMin = Math.min(yMin, ys[i]); yMax = Math.max(yMax, ys[i]); }
        }
        int points() { return xs.length; }
        int contours() { return ends.length; }

        /** This outline scaled evenly into the box (x0, y0)-(x1, y1), centred */
        Simple fit(int x0, int y0, int x1, int y1) {
            double s = Math.min((x1 - x0) / (double) (xMax - xMin), (y1 - y0) / (double) (yMax - yMin));
            double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0, ox = (xMin + xMax) / 2.0, oy = (yMin + yMax) / 2.0;
            Simple t = new Simple(); t.ends = ends.clone(); t.on = on.clone(); t.xs = new int[xs.length]; t.ys = new int[ys.length];
            for (int i = 0; i < xs.length; i++) { t.xs[i] = (int) Math.round(cx + (xs[i] - ox) * s); t.ys[i] = (int) Math.round(cy + (ys[i] - oy) * s); }
            t.bounds();
            return t;
        }

        /** The glyph record: header, contour ends, no instructions, one flag a point, every coordinate as a 16-bit delta */
        byte[] write() {
            ByteBuffer bb = ByteBuffer.allocate(10 + 2 * ends.length + 2 + xs.length * 5);
            bb.putShort((short) ends.length).putShort((short) xMin).putShort((short) yMin).putShort((short) xMax).putShort((short) yMax);
            for (int e : ends) bb.putShort((short) e);
            bb.putShort((short) 0);
            for (boolean o : on) bb.put((byte) (o ? 1 : 0));
            int v = 0; for (int x : xs) { bb.putShort((short) (x - v)); v = x; }
            v = 0; for (int y : ys) { bb.putShort((short) (y - v)); v = y; }
            return java.util.Arrays.copyOf(bb.array(), bb.position());
        }
    }
}
