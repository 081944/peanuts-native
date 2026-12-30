package dev.peanuts;

import android.app.Activity;
import android.content.Context;
import android.view.View;
import org.json.JSONObject;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;

/** Optional compiled companion owned by a dedicated game's APK. Display placement stays in Companion. */
public abstract class NativeCompanion {
    public interface Lifecycle { void start(); void stop(); }
    private static NativeCompanion active;

    /** Same states as Bridge: pending, loaded, absent or refused. */
    public abstract int state();
    public abstract View createView(Context context);

    public static void open(Activity game) {
        active = null;
        String name = "";
        String tid = game.getIntent().getStringExtra("title_id");
        try (InputStream in = game.getAssets().open("peanuts-auto.json")) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0;) bytes.write(buffer, 0, n);
            JSONObject config = new JSONObject(bytes.toString("UTF-8"));
            if (config.optString("title_id").equals(tid)) name = config.optString("native_companion");
        } catch (java.io.FileNotFoundException ignored) {
            // Generic APKs have no dedicated launch asset.
        } catch (Exception e) {
            android.util.Log.w("peanuts", "compiled companion config unavailable: " + e);
        }
        if (name.isEmpty() && "01002A000CD48000".equals(tid)) {
            name = "dev.peanuts.re6.AdaCostumes";
        }
        if (name.isEmpty()) return;
        try {
            // Only the packaged asset or built-in title map selects a class; external intents cannot supply native code.
            active = NativeCompanion.class.cast(Class.forName(name).getConstructor(Activity.class).newInstance(game));
            android.util.Log.i("peanuts", "compiled companion selected: " + name);
        } catch (Exception | LinkageError e) {
            android.util.Log.w("peanuts", "compiled companion unavailable: " + e);
        }
    }

    public static boolean selected() { return active != null; }
    public static int currentState() {
        try { return active == null ? Bridge.rtStateSafe() : active.state(); }
        catch (UnsatisfiedLinkError e) { return Bridge.RT_PENDING; }
    }
    public static View view(Context context) { return active == null ? null : active.createView(context); }
    public static void close() { active = null; }
}
