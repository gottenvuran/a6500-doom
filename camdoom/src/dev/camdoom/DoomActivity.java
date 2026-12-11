package dev.camdoom;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

public class DoomActivity extends Activity implements SurfaceHolder.Callback {
    private static final String TAG = "CamDoom";
    static final String DATA_DIR = "/data/local/tmp/doom";

    // Doom key codes (doomkeys.h)
    static final int K_RIGHT = 0xae, K_LEFT = 0xac, K_UP = 0xad, K_DOWN = 0xaf;
    static final int K_USE = 0xa2, K_FIRE = 0xa3, K_ESC = 27, K_ENTER = 13, K_TAB = 9;
    static final int K_SPEED = 0x80 + 0x36;          // KEY_RSHIFT
    static final int K_NEXTWEAPON = ']', K_PREVWEAPON = '[';  // bound in native DG_Init
    static final int K_YES = 'y';
    static final int K_STRAFE = 0x80 + 0x38;         // KEY_RALT: hold to turn left/right into sidesteps
    static final int K_STRAFE_L = 0xa0, K_STRAFE_R = 0xa1;
    static final int K_QUICKSAVE = 0x80 + 0x40, K_QUICKLOAD = 0x80 + 0x43;   // F6, F9

    // a6500 scan codes (see KEYMAP.md)
    static final int SC_UP = 103, SC_DOWN = 108, SC_LEFT = 105, SC_RIGHT = 106, SC_CENTER = 232;
    static final int SC_C1 = 622, SC_C2 = 623, SC_C3 = 595, SC_MENU = 514;
    static final int SC_REAR_DIAL_CW = 525, SC_REAR_DIAL_CCW = 526;
    static final int SC_SHUTTER_HALF = 516, SC_SHUTTER_HALF_2 = 517, SC_SHUTTER_FULL = 518;  // half press sends 516+517
    static final int SC_WHEEL_CW = 528, SC_WHEEL_CCW = 529;   // control wheel rotation: one down/up pair per click
    static final int SC_FN = 520, SC_AEL = 638, SC_MOVIE = 515;
    static final int[] NONE = {};
    static final long WHEEL_TURN_MS = 120;     // how long one wheel click holds a turn

    private static boolean started = false;

    static { System.loadLibrary("camdoom"); }
    private static native void nativeInit(String dataDir, String[] args, Bitmap frame);
    private static native boolean nativeTick(Bitmap frame);
    private static native void nativeKey(int doomKey, boolean pressed);
    private static native boolean nativeMenuActive();
    private static native void nativeSetTouch(int held);   // the buttons are drawn in C (DG_DrawFrame8)

    // Several buttons can share a Doom key (C1 and the wheel's top edge both walk forward); count presses so
    // releasing one button doesn't let go of a key another one still holds.
    private final int[] keyHeld = new int[256];

    private void send(int k, boolean pressed) {
        k &= 0xff;
        if (pressed) { if (keyHeld[k]++ == 0) nativeKey(k, true); }
        else if (keyHeld[k] > 0 && --keyHeld[k] == 0) nativeKey(k, false);
    }
    private volatile SonyAudio audio;

    static final int W = 640, H = 480;   // DG_DrawFrame8 scales Doom's 320x200 to 640x480 (2x, 2.4x: the original 4:3 look)
    private SurfaceHolder holder;
    private volatile boolean surfaceReady = false;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        SurfaceView v = new SurfaceView(this);
        holder = v.getHolder();
        holder.addCallback(this);
        v.setOnTouchListener(new android.view.View.OnTouchListener() {
            public boolean onTouch(android.view.View view, android.view.MotionEvent e) { return touch(e); }
        });
        setContentView(v);
    }

    @Override
    protected void onResume() {
        super.onResume();
        Intent i = new Intent("com.android.server.DAConnectionManagerService.AppInfoReceive");
        i.putExtra("package_name", getComponentName().getPackageName());
        i.putExtra("class_name", getComponentName().getClassName());
        sendBroadcast(i);
        setAutoPowerOff(false);
    }

    @Override
    protected void onPause() {
        Log.i(TAG, "onPause");
        if (audio != null) { audio.stop(); audio = null; }   // close the firmware audio session cleanly
        setAutoPowerOff(true);
        super.onPause();
    }

    @Override
    protected void onStop() {
        super.onStop();
        // Doom keeps global state and a game thread; simplest robust behaviour is to quit fully.
        Log.i(TAG, "onStop: exiting");
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    private void setAutoPowerOff(boolean enable) {
        Intent i = new Intent("com.android.server.DAConnectionManagerService.apo");
        i.putExtra("apo_info", enable ? "APO/NORMAL" : "APO/NO");
        sendBroadcast(i);
    }

    @Override public void surfaceCreated(SurfaceHolder h) {}

    @Override
    public void surfaceChanged(SurfaceHolder h, int format, int w, int hgt) {
        Log.i(TAG, "surface " + w + "x" + hgt + " format=" + format);
        surfaceReady = true;
        if (!started) {
            started = true;
            new Thread(new Runnable() { public void run() { gameLoop(); } }, "doom").start();
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder h) {
        Log.i(TAG, "surfaceDestroyed");
        surfaceReady = false;
    }

    private void gameLoop() {
        Bitmap frame = Bitmap.createBitmap(W, H, Bitmap.Config.RGB_565);  // matches the camera surface
        long tLock = 0, tDraw = 0, tPost = 0, tWork = 0;
        Paint black = new Paint();
        black.setColor(Color.BLACK);
        java.io.File wad = pickWad();
        if (wad == null) { Log.e(TAG, "no WAD found"); noWad = true; showNoWad(); return; }
        Log.i(TAG, "starting doom with " + wad);
        // Config and savegames live in the app's private dir: files Doom creates under DATA_DIR end up
        // owned by system on this vfat partition and the app can't open them again.
        String home = getFilesDir().getAbsolutePath();
        Log.i(TAG, "config/saves in " + home);
        nativeInit(home, doomArgs(wad), frame);
        audio = new SonyAudio();
        audio.start();
        Log.i(TAG, "doom init done");
        long frames = 0, t0 = System.currentTimeMillis();
        while (true) {
            long a = System.nanoTime();
            boolean drawn = nativeTick(frame);
            long b = System.nanoTime(); tWork += b - a;
            if (!drawn || !surfaceReady) continue;
            Canvas c = holder.lockCanvas();
            if (c == null) { try { Thread.sleep(10); } catch (InterruptedException e) {} continue; }
            long d = System.nanoTime(); tLock += d - b;
            int x = (c.getWidth() - W) / 2, y = (c.getHeight() - H) / 2;
            if (y > 0) {   // black bars only; the bitmap covers the rest
                c.drawRect(0, 0, c.getWidth(), y, black);
                c.drawRect(0, y + H, c.getWidth(), c.getHeight(), black);
            }
            c.drawBitmap(frame, x, y, null);
            long e2 = System.nanoTime(); tDraw += e2 - d;
            holder.unlockCanvasAndPost(c);
            tPost += System.nanoTime() - e2;
            if (++frames % 100 == 0) {
                long t = System.currentTimeMillis();
                Log.i(TAG, "frames=" + frames + " fps=" + (100000 / Math.max(1, t - t0))
                        + " ms/frame: work=" + tWork / 100000000.0 + " lock=" + tLock / 100000000.0
                        + " draw=" + tDraw / 100000000.0 + " post=" + tPost / 100000000.0);
                tWork = tLock = tDraw = tPost = 0;
                t0 = t;
            }
        }
    }

    /** Where WADs are looked for, in order: the memory card's DOOM folder, then the adb-pushed folder. */
    private static java.io.File[] wadDirs() {
        return new java.io.File[] {
            new java.io.File(android.os.Environment.getExternalStorageDirectory(), "DOOM"),
            new java.io.File(DATA_DIR),
        };
    }

    /** Case-insensitive lookup (FAT cards usually hold DOOM1.WAD); null if absent. */
    private static java.io.File findIn(java.io.File dir, String name) {
        String[] list = dir.list();
        if (list == null) return null;
        for (String n : list)
            if (n.equalsIgnoreCase(name)) {
                java.io.File f = new java.io.File(dir, n);
                if (f.canRead()) return f;
            }
        return null;
    }

    /** The best IWAD found: doom2 > doom > doom1 (shareware) > Freedoom; null if there is none. */
    private static java.io.File pickWad() {
        String[] names = { "doom2.wad", "doom.wad", "doom1.wad", "freedoom2.wad", "freedoom1.wad" };
        for (java.io.File dir : wadDirs()) {
            String[] list = dir.list();
            Log.i(TAG, "wad dir " + dir + ": " + (list == null ? "not readable" : list.length + " entries"));
        }
        for (String n : names)
            for (java.io.File dir : wadDirs()) {
                java.io.File f = findIn(dir, n);
                if (f != null) return f;
            }
        return null;
    }

    /** -iwad plus "-file" with every .wad in the IWAD folder's PWAD subfolder (add-on maps), in name order. */
    private static String[] doomArgs(java.io.File iwad) {
        java.util.ArrayList<String> args = new java.util.ArrayList<String>();
        args.add("camdoom");
        args.add("-iwad");
        args.add(iwad.getPath());
        java.io.File pdir = findIn(iwad.getParentFile(), "pwad");
        String[] pwads = pdir == null ? null : pdir.list();
        if (pwads != null) {
            java.util.Arrays.sort(pwads, String.CASE_INSENSITIVE_ORDER);
            boolean first = true;
            for (String n : pwads) {
                if (!n.toLowerCase(java.util.Locale.ROOT).endsWith(".wad")) continue;
                if (first) { args.add("-file"); first = false; }
                args.add(new java.io.File(pdir, n).getPath());
                Log.i(TAG, "pwad " + n);
            }
        }
        return args.toArray(new String[args.size()]);
    }

    private volatile boolean noWad;

    /** No WAD anywhere: explain where to put one until the user leaves with MENU. */
    private void showNoWad() {
        Paint p = new Paint();
        p.setColor(Color.WHITE);
        p.setTextSize(22);
        p.setAntiAlias(true);
        String[] lines = {
            "CamDoom: no game data (WAD file) found.",
            "",
            "Copy DOOM1.WAD (shareware), DOOM.WAD, DOOM2.WAD",
            "or FREEDOOM1.WAD into a folder named DOOM",
            "at the top of the memory card, then start again.",
            "",
            "Press MENU to leave.",
        };
        while (true) {
            if (surfaceReady) {
                Canvas c = holder.lockCanvas();
                if (c != null) {
                    c.drawColor(Color.BLACK);
                    for (int i = 0; i < lines.length; i++) c.drawText(lines[i], 30, 120 + i * 34, p);
                    holder.unlockCanvasAndPost(c);
                }
            }
            try { Thread.sleep(500); } catch (InterruptedException e) { return; }
        }
    }

    private int[] map(int scan) {
        switch (scan) {
            case SC_CENTER: return new int[] { K_USE, K_ENTER, K_YES }; // use in game, select/confirm in menus
            case SC_C1:     return new int[] { K_UP };     // walk forward
            case SC_C2:     return new int[] { K_DOWN };   // walk back
            case SC_C3:     return new int[] { K_TAB };
            case SC_MENU:   return new int[] { K_ESC };
            case SC_REAR_DIAL_CW:  return new int[] { K_NEXTWEAPON };
            case SC_REAR_DIAL_CCW: return new int[] { K_PREVWEAPON };
            case SC_SHUTTER_FULL: return new int[] { K_FIRE };
            case SC_SHUTTER_HALF: case SC_SHUTTER_HALF_2: return NONE;   // half press does nothing
            case SC_AEL:    return NONE;                  // unused
            case SC_FN:     return new int[] { K_QUICKSAVE };
            case SC_MOVIE:  return new int[] { K_QUICKLOAD };
        }
        return null;
    }

    // The control wheel only sends instant down/up pairs, too short for Doom to see; each click instead holds
    // a turn for WHEEL_TURN_MS, extended while the wheel keeps turning (with AEL held Doom makes it a sidestep).
    private final android.os.Handler ui = new android.os.Handler();
    private int wheelKey;
    private final Runnable wheelRelease = new Runnable() {
        public void run() { if (wheelKey != 0) { send(wheelKey, false); wheelKey = 0; } }
    };

    private void wheelClick(int key) {
        ui.removeCallbacks(wheelRelease);
        if (wheelKey != key) {
            if (wheelKey != 0) send(wheelKey, false);
            wheelKey = key;
            send(key, true);
        }
        ui.postDelayed(wheelRelease, WHEEL_TURN_MS);
    }

    // ---- on-screen touch buttons: run forward / back (bottom left, above the status bar) ----
    // Drawn by DG_DrawFrame8 in C; these boxes must match s_touchBox there.
    static final android.graphics.Rect TOUCH_FWD = new android.graphics.Rect(10, 228, 92, 310);
    static final android.graphics.Rect TOUCH_BACK = new android.graphics.Rect(10, 318, 92, 400);
    static final int TOUCH_SLOP = 12;   // fingers are wider than the drawn box
    private volatile int touchHeld;     // bit 0 forward, bit 1 back
    private boolean loggedTouch;

    private static boolean hit(android.graphics.Rect r, float x, float y) {
        return x >= r.left - TOUCH_SLOP && x < r.right + TOUCH_SLOP && y >= r.top - TOUCH_SLOP && y < r.bottom + TOUCH_SLOP;
    }

    private boolean touch(android.view.MotionEvent e) {
        int action = e.getActionMasked();
        if (!loggedTouch) { loggedTouch = true; Log.i(TAG, "touch " + e); }
        int held = 0;
        if (action != android.view.MotionEvent.ACTION_UP && action != android.view.MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                if (action == android.view.MotionEvent.ACTION_POINTER_UP && i == e.getActionIndex()) continue;
                float x = e.getX(i), y = e.getY(i);
                if (hit(TOUCH_FWD, x, y)) held |= 1;
                else if (hit(TOUCH_BACK, x, y)) held |= 2;
            }
        }
        int changed = held ^ touchHeld;
        if ((changed & 1) != 0) { boolean p = (held & 1) != 0; send(K_UP, p); send(K_SPEED, p); }
        if ((changed & 2) != 0) { boolean p = (held & 2) != 0; send(K_DOWN, p); send(K_SPEED, p); }
        touchHeld = held;
        nativeSetTouch(held);
        return true;
    }

    // Wheel edges: in the game up/down walk and left/right sidestep (turning is the wheel rotation); in menus
    // they keep their directions. dirSent remembers what each edge pressed so its release matches.
    private final java.util.HashMap<Integer, Integer> dirSent = new java.util.HashMap<Integer, Integer>();

    private void direction(int sc, boolean pressed) {
        if (pressed) {
            if (dirSent.containsKey(sc)) return;
            boolean menu = nativeMenuActive();
            int k = sc == SC_UP ? K_UP : sc == SC_DOWN ? K_DOWN
                  : sc == SC_LEFT ? (menu ? K_LEFT : K_STRAFE_L) : (menu ? K_RIGHT : K_STRAFE_R);
            send(k, true);
            dirSent.put(sc, k);
        } else {
            Integer k = dirSent.remove(sc);
            if (k != null) send(k, false);
        }
    }

    private boolean handle(KeyEvent e, boolean pressed) {
        if (e.getRepeatCount() > 0) return true;    // Doom tracks held keys itself
        Log.i(TAG, "key " + (pressed ? "down" : "up") + " scan=" + e.getScanCode() + " code=" + e.getKeyCode());
        int sc = e.getScanCode();
        if (noWad) {
            if (sc == SC_MENU && !pressed) finish();
            return true;
        }
        if (sc == SC_WHEEL_CW || sc == SC_WHEEL_CCW) {
            if (!pressed) return true;
            if (nativeMenuActive()) {   // menu: one step per click
                int k = sc == SC_WHEEL_CW ? K_DOWN : K_UP;
                send(k, true);
                send(k, false);
            } else {
                wheelClick(sc == SC_WHEEL_CW ? K_RIGHT : K_LEFT);
            }
            return true;
        }
        if (sc == SC_UP || sc == SC_DOWN || sc == SC_LEFT || sc == SC_RIGHT) {
            direction(sc, pressed);
            return true;
        }
        int[] keys = map(sc);
        if (keys == null) return false;
        for (int k : keys) send(k, pressed);
        return true;
    }

    @Override public boolean onKeyDown(int k, KeyEvent e) { return handle(e, true) || super.onKeyDown(k, e); }
    @Override public boolean onKeyUp(int k, KeyEvent e) { return handle(e, false) || super.onKeyUp(k, e); }
}
