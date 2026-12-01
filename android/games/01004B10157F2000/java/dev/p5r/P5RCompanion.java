package dev.p5r;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import dev.peanuts.NativeCompanion;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

/** P5R roadmaps and live player marker, following the user's NX2Android companion. */
public final class P5RCompanion extends NativeCompanion {
    private static final String BUILD = "d4b150b29a931cd381e2a30318fc299f";
    private final File maps;
    private JSONObject fields;

    public P5RCompanion(Activity game) {
        maps = new File(game.getIntent().getStringExtra("game"), "peanuts/p5r-map");
    }
    private static native int ready();
    private static native void snapshot(float[] result);
    @Override public int state() { return ready(); }
    @Override public View createView(Context context) { return new MapView(context); }

    private synchronized JSONObject fields() throws Exception {
        if (fields == null) {
            File index = new File(maps, "index.json");
            if (index.length() > 4 * 1024 * 1024) throw new IllegalArgumentException("Map index too large");
            JSONObject root = new JSONObject(new String(Files.readAllBytes(index.toPath()), StandardCharsets.UTF_8));
            if (root.getInt("format") != 1 || !BUILD.equals(root.getString("build")))
                throw new IllegalArgumentException("Map index build mismatch");
            fields = root.getJSONObject("fields");
        }
        return fields;
    }

    private final class MapView extends View implements NativeCompanion.Lifecycle {
        private final Handler ui = new Handler(Looper.getMainLooper());
        private ExecutorService worker;
        private Future<?> job;
        private final float[] state = new float[10];
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
        private final Path arrow = new Path();
        private final RectF[] buttons = {new RectF(), new RectF(), new RectF(), new RectF(), new RectF()};
        private final ScaleGestureDetector pinch;
        private boolean requested, polling, hasPlayer, follow = true, dragging, loading;
        private int major = -1, minor = -1, layer, layers = 1, generation, day, phase;
        private Bitmap map;
        private float originX, originY, units = 1, playerX, playerY, yaw;
        private float centerX, centerY, zoom = 1, fitZoom = 1, lastX, lastY;
        private final float[] trailX = new float[48], trailY = new float[48];
        private int trailCount;
        private String message = "Waiting for exploration";

        MapView(Context context) {
            super(context);
            setFocusable(false);
            pinch = new ScaleGestureDetector(context, new ScaleGestureDetector.SimpleOnScaleGestureListener() {
                @Override public boolean onScale(ScaleGestureDetector detector) {
                    zoom = Math.max(.1f, Math.min(8f, zoom * detector.getScaleFactor()));
                    invalidate(); return true;
                }
            });
        }

        @Override public void start() { requested = true; updatePolling(); }
        @Override public void stop() {
            requested = false; updatePolling();
            generation++;
            if (job != null) job.cancel(false);
            loading = false;
        }
        @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); updatePolling(); }
        @Override protected void onDetachedFromWindow() {
            stop();
            if (worker != null) { worker.shutdownNow(); worker = null; }
            super.onDetachedFromWindow();
        }
        @Override protected void onWindowVisibilityChanged(int visibility) {
            super.onWindowVisibilityChanged(visibility);
            // View receives this callback during its superclass constructor, before field initialization.
            if (ui != null) updatePolling();
        }
        private void updatePolling() {
            boolean next = requested && isAttachedToWindow() && getWindowVisibility() == VISIBLE;
            if (next == polling) return;
            polling = next;
            ui.removeCallbacks(tick);
            if (next) ui.post(tick);
        }
        private final Runnable tick = new Runnable() {
            @Override public void run() {
                if (!polling) return;
                try { snapshot(state); } catch (UnsatisfiedLinkError e) { state[0] = 0; }
                day = Math.round(state[7]); phase = Math.round(state[8]);
                hasPlayer = state[0] > .5f;
                if (hasPlayer) {
                    int nextMajor = Math.round(state[1]), nextMinor = Math.round(state[2]);
                    playerX = state[3]; playerY = state[5]; yaw = state[6];
                    if (nextMajor != major || nextMinor != minor) {
                        major = nextMajor; minor = nextMinor; layer = 0; map = null;
                        trailCount = 0; follow = true; loadMap();
                    } else if (map == null && !loading && message.equals("Loading map")) loadMap();
                    if (map != null) {
                        float mx = playerX / units + originX, my = playerY / units + originY;
                        if (follow) { centerX += (mx - centerX) * .35f; centerY += (my - centerY) * .35f; }
                        if (trailCount == 0 || Math.hypot(mx - trailX[trailCount - 1], my - trailY[trailCount - 1]) > 5) {
                            if (trailCount == trailX.length) {
                                System.arraycopy(trailX, 1, trailX, 0, --trailCount);
                                System.arraycopy(trailY, 1, trailY, 0, trailCount);
                            }
                            trailX[trailCount] = mx; trailY[trailCount++] = my;
                        }
                    }
                } else if (major != -1) {
                    generation++; major = minor = -1; map = null; loading = false; trailCount = 0;
                    message = "Waiting for exploration";
                }
                invalidate();
                ui.postDelayed(this, 50);
            }
        };

        private void loadMap() {
            if (worker == null) worker = Executors.newSingleThreadExecutor();
            if (job != null) job.cancel(false);
            final int token = ++generation, wantedLayer = layer, wantedMajor = major, wantedMinor = minor;
            loading = true; message = "Loading map";
            job = worker.submit(() -> {
                Bitmap image = null;
                JSONObject field = null, asset = null;
                String error = "No map for this area";
                try {
                    field = fields().optJSONObject(String.format(Locale.ROOT, "%03d_%03d", wantedMajor, wantedMinor));
                    if (field != null) {
                        JSONArray pages = field.getJSONArray("layers");
                        asset = pages.optJSONObject(wantedLayer);
                        if (asset != null) {
                            String name = asset.getString("file");
                            if (!name.matches("RMAP_[0-9]+_[0-9]+_[0-9]+\\.png")) throw new IllegalArgumentException("Invalid map path");
                            int w = asset.getInt("width"), h = asset.getInt("height");
                            if (Math.min(w, h) < 1 || Math.max(w, h) > 4096) throw new IllegalArgumentException("Invalid map size");
                            File source = new File(maps, name);
                            BitmapFactory.Options options = new BitmapFactory.Options(); options.inJustDecodeBounds = true;
                            BitmapFactory.decodeFile(source.getPath(), options);
                            if (options.outWidth != w || options.outHeight != h) throw new IllegalArgumentException("Map dimensions differ");
                            image = BitmapFactory.decodeFile(source.getPath());
                        }
                    }
                } catch (Exception e) {
                    error = "Map resources unavailable";
                    android.util.Log.w("p5r-map", "Cannot load roadmap: " + e);
                }
                final Bitmap loaded = image;
                final JSONObject metadata = field, picture = asset;
                final String status = error;
                ui.post(() -> {
                    if (token != generation || !requested) { if (loaded != null) loaded.recycle(); return; }
                    loading = false; map = loaded; message = status;
                    if (loaded != null && metadata != null && picture != null) {
                        layers = metadata.optJSONArray("layers").length();
                        units = (float)metadata.optDouble("scale", 1);
                        if (!Float.isFinite(units) || units <= 0) { map = null; message = "Invalid map scale"; return; }
                        originX = loaded.getWidth() * .5f + (float)metadata.optDouble("ox");
                        originY = loaded.getHeight() * .5f + (float)metadata.optDouble("oy");
                        JSONArray bounds = picture.optJSONArray("bounds");
                        float left = bounds == null ? 0 : (float)bounds.optDouble(0), top = bounds == null ? 0 : (float)bounds.optDouble(1);
                        float right = bounds == null ? loaded.getWidth() : (float)bounds.optDouble(2);
                        float bottom = bounds == null ? loaded.getHeight() : (float)bounds.optDouble(3);
                        centerX = (left + right) * .5f; centerY = (top + bottom) * .5f;
                        fitZoom = Math.max(.1f, Math.min(4f, Math.min(980f / Math.max(64, right - left),
                                (logicalHeight() - 240) / Math.max(64, bottom - top)) * .85f));
                        zoom = fitZoom; trailCount = 0;
                        android.util.Log.i("p5r-map", "Loaded field " + wantedMajor + "/" + wantedMinor + ", layer " + wantedLayer);
                    }
                    invalidate();
                });
            });
        }

        private float scale() { return Math.max(1, getWidth()) / 1080f; }
        private float logicalHeight() { return getHeight() > 0 ? getHeight() / scale() : 940; }
        private void text(Canvas canvas, String label, float x, float y, float size, int color) {
            paint.setStyle(Paint.Style.FILL); paint.setColor(color); paint.setTextSize(size);
            paint.setTypeface(android.graphics.Typeface.DEFAULT_BOLD); canvas.drawText(label, x, y, paint);
        }
        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float h = logicalHeight(), midY = (h - 10) * .5f;
            canvas.save(); canvas.scale(scale(), scale()); canvas.drawColor(0xff0a0a0d);
            paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(2); paint.setColor(0xff191920);
            for (int x = -1080; x < 2160; x += 72) canvas.drawLine(x, 0, x + h * .35f, h, paint);
            canvas.save(); canvas.clipRect(0, 110, 1080, h - 130);
            if (map != null && hasPlayer) {
                paint.setStyle(Paint.Style.FILL); paint.setColor(Color.WHITE);
                canvas.save(); canvas.translate(540, midY); canvas.scale(zoom, zoom); canvas.translate(-centerX, -centerY);
                canvas.drawBitmap(map, 0, 0, paint); canvas.restore();
                paint.setColor(0x99ff2a3c); paint.setStrokeWidth(4);
                for (int i = 1; i < trailCount; i++) canvas.drawLine(540 + (trailX[i - 1] - centerX) * zoom,
                        midY + (trailY[i - 1] - centerY) * zoom, 540 + (trailX[i] - centerX) * zoom, midY + (trailY[i] - centerY) * zoom, paint);
                canvas.save(); canvas.translate(540 + (playerX / units + originX - centerX) * zoom,
                        midY + (playerY / units + originY - centerY) * zoom); canvas.rotate(180 - (float)Math.toDegrees(yaw));
                arrow.reset(); arrow.moveTo(0, -25); arrow.lineTo(17, 17); arrow.lineTo(0, 7); arrow.lineTo(-17, 17); arrow.close();
                paint.setColor(Color.WHITE); paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(6); canvas.drawPath(arrow, paint);
                paint.setStyle(Paint.Style.FILL); paint.setColor(0xffe60012); canvas.drawPath(arrow, paint); canvas.restore();
            } else text(canvas, loading ? "Loading map" : message, 65, midY, 42, Color.WHITE);
            canvas.restore();
            paint.setColor(0xffe60012); paint.setStyle(Paint.Style.FILL); canvas.drawRect(0, 0, 1080, 105, paint);
            text(canvas, "PHANTOM NAVIGATION", 28, 49, 39, Color.WHITE);
            text(canvas, hasPlayer ? String.format(Locale.ROOT, "FIELD %03d / %03d", major, minor) : "PERSONA 5 ROYAL", 30, 84, 23, Color.WHITE);
            text(canvas, "DAY " + day + "   TIME " + phase, 760, 80, 22, Color.WHITE);
            String[] labels = {follow ? "FOLLOW ON" : "FOLLOW OFF", "+", "-", "RESET", "FLOOR " + (layer + 1) + " / " + layers};
            float[] widths = {230, 100, 100, 170, 300};
            float x = 24;
            for (int i = 0; i < buttons.length; i++) {
                buttons[i].set(x, h - 105, x + widths[i], h - 30);
                paint.setColor(i == 0 && follow ? 0xffe60012 : 0xff25252e); canvas.drawRoundRect(buttons[i], 8, 8, paint);
                text(canvas, labels[i], x + 15, h - 59, 24, Color.WHITE); x += widths[i] + 12;
            }
            canvas.restore();
        }
        @Override public boolean onTouchEvent(MotionEvent event) {
            pinch.onTouchEvent(event);
            float x = event.getX() / scale(), y = event.getY() / scale();
            switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                for (int i = 0; i < buttons.length; i++) if (buttons[i].contains(x, y)) {
                    if (i == 0) follow = !follow;
                    if (i == 1) zoom = Math.min(8, zoom * 1.3f);
                    if (i == 2) zoom = Math.max(.1f, zoom / 1.3f);
                    if (i == 3) { follow = true; zoom = fitZoom; }
                    if (i == 4 && hasPlayer && layers > 1) { layer = (layer + 1) % layers; map = null; loadMap(); }
                    invalidate(); return true;
                }
                lastX = x; lastY = y; dragging = true; return true;
            case MotionEvent.ACTION_MOVE:
                if (dragging && !pinch.isInProgress() && event.getPointerCount() == 1) {
                    centerX -= (x - lastX) / zoom; centerY -= (y - lastY) / zoom;
                    lastX = x; lastY = y; follow = false; invalidate();
                }
                return true;
            case MotionEvent.ACTION_UP: performClick(); dragging = false; return true;
            case MotionEvent.ACTION_CANCEL: dragging = false; return true;
            default: return true;
            }
        }
        @Override public boolean performClick() { super.performClick(); return true; }
    }
}
