package dev.peanuts.app;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Color;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/**
 * PEANUTS: secondary display Presentation for live 60 fps Vulkan sub-screen output (DM_VK_SUBSCREEN).
 * Hosts a non-focusable SurfaceView on the secondary display (e.g. AYN Thor Screen-2), hands its
 * Surface to Native.setSubSurface (nxhost_set_sub_window), and maps touches inside the centered
 * aspect-fitted picture rectangle directly to Native.subTouch (Switch touchscreen 0..1).
 */
final class SubScreenDisplay {
    private static final String TAG = "nxnative";
    private static SubPresentation shown;
    private static DisplayManager dm;
    private static DisplayManager.DisplayListener listener;
    private static Activity host;
    private static int srcW, srcH;
    private static boolean away;

    private SubScreenDisplay() {}

    static boolean active() { return srcW > 0 && srcH > 0; }

    static int[] parseSize(String spec) {
        if (spec == null || spec.isEmpty()) return null;
        int x = spec.indexOf('x');
        if (x <= 0) x = spec.indexOf('X');
        if (x <= 0 || x >= spec.length() - 1) return null;
        try {
            int w = Integer.parseInt(spec.substring(0, x).trim());
            int h = Integer.parseInt(spec.substring(x + 1).trim());
            return (w > 0 && h > 0) ? new int[]{w, h} : null;
        } catch (NumberFormatException e) {
            return null;
        }
    }

    static void start(Activity game, int w, int h) {
        stop();
        if (w <= 0 || h <= 0) return;
        host = game;
        srcW = w;
        srcH = h;
        away = false;
        dm = (DisplayManager) game.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return;
        listener = new DisplayManager.DisplayListener() {
            @Override public void onDisplayAdded(int displayId) { if (!away && shown == null) open(); }
            @Override public void onDisplayRemoved(int displayId) {
                if (shown != null && shown.getDisplay().getDisplayId() == displayId) close();
            }
            @Override public void onDisplayChanged(int displayId) {}
        };
        dm.registerDisplayListener(listener, new Handler(Looper.getMainLooper()));
        open();
    }

    static void away() {
        away = true;
        close();
    }

    static void back(Activity game) {
        if (!active()) return;
        host = game;
        away = false;
        if (shown == null) open();
    }

    static void stop() {
        away = false;
        close();
        if (dm != null && listener != null) dm.unregisterDisplayListener(listener);
        listener = null;
        dm = null;
        host = null;
        srcW = 0;
        srcH = 0;
    }

    private static Display findSecond(Activity game) {
        if (dm == null || game == null) return null;
        Display cur = game.getDisplay();
        int curId = cur != null ? cur.getDisplayId() : Display.DEFAULT_DISPLAY;
        Display sec = dev.peanuts.screens.Screens.deviceScreen(game, dm, curId);
        if (sec != null) return sec;
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            if (d.getDisplayId() != curId && d.isValid()) return d;
        }
        for (Display d : dm.getDisplays()) {
            if (d.getDisplayId() != curId && d.getDisplayId() != Display.DEFAULT_DISPLAY && d.isValid()) return d;
        }
        return null;
    }

    private static void open() {
        if (host == null || host.isFinishing() || host.isDestroyed() || shown != null) return;
        Display d = findSecond(host);
        if (d == null) {
            Log.i(TAG, "subscreen: no secondary display found yet");
            return;
        }
        try {
            SubPresentation p = new SubPresentation(host, d, srcW, srcH);
            p.show();
            shown = p;
            Log.i(TAG, "subscreen: opened Presentation on display " + d.getDisplayId() + " (" + d.getName() + ") for " + srcW + "x" + srcH);
        } catch (RuntimeException e) {
            Log.w(TAG, "subscreen: failed to open Presentation: " + e.getMessage());
        }
    }

    private static void close() {
        if (shown != null) {
            try { shown.dismiss(); } catch (RuntimeException ignored) {}
            shown = null;
        }
        Native.setSubSurface(null);
    }

    private static final class SubPresentation extends Presentation implements SurfaceHolder.Callback {
        private final int subW, subH;
        private SurfaceView sv;

        SubPresentation(Context outer, Display display, int w, int h) {
            super(outer, display);
            this.subW = w;
            this.subH = h;
        }

        @Override protected void onCreate(Bundle saved) {
            super.onCreate(saved);
            Window w = getWindow();
            if (w != null) {
                w.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                w.setDecorFitsSystemWindows(false);
                WindowManager.LayoutParams lp = w.getAttributes();
                lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
                w.setAttributes(lp);
            }
            sv = new SurfaceView(getContext());
            sv.setBackgroundColor(Color.TRANSPARENT);
            sv.getHolder().addCallback(this);
            sv.setOnTouchListener((v, e) -> handleTouch(v.getWidth(), v.getHeight(), e));
            setContentView(sv);
            if (w != null) {
                WindowInsetsController c = w.getInsetsController();
                if (c != null) {
                    c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                    c.hide(WindowInsets.Type.systemBars());
                }
            }
        }

        private boolean handleTouch(int vw, int vh, MotionEvent e) {
            if (vw <= 0 || vh <= 0 || subW <= 0 || subH <= 0) return false;
            // Centered aspect-preserving rectangle matching vka_fit_rect(..., stretch=0, size=100, 5000, 5000)
            float rw, rh;
            if ((long) vw * subH > (long) vh * subW) {
                rh = vh;
                rw = (float) vh * subW / subH;
            } else {
                rw = vw;
                rh = (float) vw * subH / subW;
            }
            float rx = (vw - rw) * 0.5f;
            float ry = (vh - rh) * 0.5f;

            int action = e.getActionMasked();
            if (action == MotionEvent.ACTION_CANCEL) {
                Native.subTouch(action, 0, 0f, 0f);
                return true;
            }
            if (action == MotionEvent.ACTION_MOVE) {
                for (int i = 0, n = e.getPointerCount(); i < n; i++) {
                    float u = clamp01((e.getX(i) - rx) / rw);
                    float v = clamp01((e.getY(i) - ry) / rh);
                    Native.subTouch(action, e.getPointerId(i), u, v);
                }
                return true;
            }
            int idx = e.getActionIndex();
            int id = e.getPointerId(idx);
            float u = (e.getX(idx) - rx) / rw;
            float v = (e.getY(idx) - ry) / rh;
            if ((action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN)
                    && (u < 0f || u > 1f || v < 0f || v > 1f)) {
                return true;   // tap on black letterbox bar: ignore
            }
            Native.subTouch(action, id, clamp01(u), clamp01(v));
            return true;
        }

        private static float clamp01(float f) { return f < 0f ? 0f : (f > 1f ? 1f : f); }

        @Override public void surfaceCreated(SurfaceHolder h) { Native.setSubSurface(h.getSurface()); }
        @Override public void surfaceChanged(SurfaceHolder h, int fmt, int w, int ht) { Native.setSubSurface(h.getSurface()); }
        @Override public void surfaceDestroyed(SurfaceHolder h) { Native.setSubSurface(null); }
    }
}
