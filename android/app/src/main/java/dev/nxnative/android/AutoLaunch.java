package dev.nxnative.android;

import android.content.Context;
import android.content.Intent;
import android.content.res.AssetManager;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * PEANUTS per-game APK: fills the launcher Intent from assets/peanuts-auto.json so opening the app
 * starts its one game (MainActivity.fromIntent's "game", "pack", "save" and "run" extras). A normal
 * launch that already names a game, and a re-created activity, are left alone.
 */
final class AutoLaunch {
    private static final String CONFIG = "peanuts-auto.json";
    private static boolean skipDriverPrompt;

    private AutoLaunch() {}

    /** A per-game APK: the system driver's Turnip recommendation is skipped (the setting stays in Game settings). */
    static boolean skipDriverPrompt() { return skipDriverPrompt; }

    /** PEANUTS: optional DM_VK_SUBSCREEN spec (e.g. "854x480") from assets/peanuts-auto.json. */
    static String subscreen(Context c) {
        try {
            return read(c).optString("subscreen", "");
        } catch (Exception e) {
            return "";
        }
    }

    /** PEANUTS: optional extra host env entries ("env": { "KEY": "VALUE" }) from assets/peanuts-auto.json. */
    static java.util.List<String> extraEnv(Context c) {
        java.util.List<String> out = new java.util.ArrayList<>();
        try {
            JSONObject env = read(c).optJSONObject("env");
            if (env == null) return out;
            java.util.Iterator<String> it = env.keys();
            while (it.hasNext()) {
                String k = it.next();
                if (k == null || k.isEmpty()) continue;
                String v = env.optString(k, "");
                if (!v.isEmpty()) out.add(k + "=" + v);
            }
        } catch (Exception ignored) {
        }
        return out;
    }

    /** @return true when this launch was filled from the per-game config */
    static boolean fill(Context c, Intent i) {
        if (i.hasExtra("game")) return false;
        try {
            JSONObject o = read(c);
            String game = o.optString("game", "");
            if (game.isEmpty()) return false;
            String pack = o.optString("pack", "");
            String save = o.optString("save", "");
            i.putExtra("game", game);
            if (!pack.isEmpty()) i.putExtra("pack", pack);
            if (!save.isEmpty()) i.putExtra("save", save);
            i.putExtra("run", o.optBoolean("run", true));
            skipDriverPrompt = o.optBoolean("skip_driver_prompt", true);
            String companion = o.optString("companion", "");
            if (!companion.isEmpty() && !pack.isEmpty()) installCompanion(c, pack, companion);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    /** Seeds a dedicated edition's language once, after its portable settings are available, and refreshes PN_BUILD_ID for companion modules. */
    static void seedLanguage(Context c, String titleId) {
        try {
            JSONObject o = read(c);
            String game = o.optString("game", "");
            if (!game.isEmpty()) dev.peanuts.build.GameEnv.ensureBuildId(c, titleId, new File(game));
            String cfgId = o.optString("title_id", "");
            if (cfgId.isEmpty()) cfgId = o.optString("titleId", "");
            if (!titleId.equals(cfgId)) return;
            String code = o.optString("language", "");
            android.content.SharedPreferences prefs = Prefs.of(c);
            if (java.util.Arrays.asList(GameLanguage.CODES).contains(code)) {
                String marker = "auto_language_seeded@" + titleId;
                if (!prefs.getBoolean(marker, false)) {
                    // Preserve an existing choice. The marker also preserves a later return to Phone language.
                    if (Prefs.gameLang(c, titleId) == null) Prefs.gameLang(c, titleId, code);
                    prefs.edit().putBoolean(marker, true).commit();
                }
            }
            Integer rs = ResScale.codeOf(o.optString("res_scale", ""));
            if (rs != null) {
                String rsMarker = "auto_res_scale_seeded@" + titleId;
                if (!prefs.getBoolean(rsMarker, false)) {
                    if (!ResScale.own(c, titleId)) ResScale.set(c, titleId, rs);
                    prefs.edit().putBoolean(rsMarker, true).commit();
                }
            }
            if (o.has("lsfg")) {
                String lsfgMarker = "auto_lsfg_seeded@" + titleId;
                if (!prefs.getBoolean(lsfgMarker, false)) {
                    android.content.SharedPreferences.Editor ed = prefs.edit().putBoolean(lsfgMarker, true);
                    if (!prefs.contains("lsfg")) ed.putBoolean("lsfg", o.optBoolean("lsfg", false));
                    int mult = o.optInt("lsfg_mult", 0);
                    if ((mult == 2 || mult == 3 || mult == 4) && !prefs.contains("lsfg_mult")) ed.putInt("lsfg_mult", mult);
                    ed.commit();
                }
            }
            int upMode = Recommend.index(Recommend.UPSCALERS, o.optString("upscaler", ""));
            if (upMode >= 0) {
                String upMarker = "auto_upscaler_seeded@" + titleId;
                if (!prefs.getBoolean(upMarker, false)) {
                    if (!GameUpscaler.ownMode(c, titleId)) GameUpscaler.mode(c, titleId, upMode);
                    prefs.edit().putBoolean(upMarker, true).commit();
                }
            }
        } catch (Exception e) {
            // Generic APKs have no per-game config. An unavailable settings folder is checked at launch.
        }
    }

    private static JSONObject read(Context c) throws Exception {
        try (InputStream in = c.getAssets().open(CONFIG)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            return new JSONObject(out.toString(StandardCharsets.UTF_8.name()));
        }
    }

    /** Copies assets/<companion> to <pack>/../peanuts/<name>, the root the companion runtime scans. */
    private static void installCompanion(Context c, String pack, String companion) {
        File parent = new File(pack).getParentFile();
        if (parent == null) return;
        File dst = new File(new File(parent, "peanuts"), new File(companion).getName());
        if (new File(dst, "dualscreen/manifest.json").isFile()) return;
        copy(c.getAssets(), companion, dst);
    }

    private static void copy(AssetManager am, String src, File dst) {
        try {
            String[] names = am.list(src);
            if (names != null && names.length > 0) {
                if (!dst.isDirectory() && !dst.mkdirs()) return;
                for (String name : names) copy(am, src + "/" + name, new File(dst, name));
                return;
            }
            File parent = dst.getParentFile();
            if (parent != null && !parent.isDirectory() && !parent.mkdirs()) return;
            try (InputStream in = am.open(src); java.io.OutputStream out = new java.io.FileOutputStream(dst)) {
                byte[] buf = new byte[8192];
                for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            }
        } catch (IOException | SecurityException e) {
            // First run before shared-storage access is granted: the next launch tries again.
        }
    }
}
