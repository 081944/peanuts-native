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

    static void open(Activity game) {
        active = null;
        try (InputStream in = game.getAssets().open("peanuts-auto.json")) {
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0;) bytes.write(buffer, 0, n);
            JSONObject config = new JSONObject(bytes.toString("UTF-8"));
            if (!config.optString("title_id").equals(game.getIntent().getStringExtra("title_id"))) return;
            String name = config.optString("native_companion");
            if (name.isEmpty()) return;
            // Only the packaged asset selects a class; external intents cannot supply native code.
            active = NativeCompanion.class.cast(Class.forName(name).getConstructor(Activity.class).newInstance(game));
            android.util.Log.i("peanuts", "compiled companion selected: " + name);
        } catch (java.io.FileNotFoundException ignored) {
            // Generic APKs have no dedicated launch asset.
        } catch (Exception | LinkageError e) {
            android.util.Log.w("peanuts", "compiled companion unavailable: " + e);
        }
    }

    static boolean selected() { return active != null; }
    static int currentState() {
        try { return active == null ? Bridge.rtStateSafe() : active.state(); }
        catch (UnsatisfiedLinkError e) { return Bridge.RT_PENDING; }
    }
    static View view(Context context) { return active == null ? null : active.createView(context); }
    static void close() { active = null; }
}
