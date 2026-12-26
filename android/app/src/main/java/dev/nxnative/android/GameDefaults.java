package dev.nxnative.android;

import android.content.Context;
import android.content.SharedPreferences;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Built-in per-game tuning, language, and existing save-folder defaults for the generic APK,
 * consolidated from the per-game branches. Seeded once per title so user edits in Game Settings
 * are preserved.
 */
final class GameDefaults {
    private static final class Entry {
        final String language;
        final String resScale;
        final String upscaler;
        final Boolean lsfg;
        final int lsfgMult;
        final String subscreen;
        final String[] env;

        Entry(String language, String resScale, String upscaler, Boolean lsfg, int lsfgMult, String subscreen, String... env) {
            this.language = language;
            this.resScale = resScale;
            this.upscaler = upscaler;
            this.lsfg = lsfg;
            this.lsfgMult = lsfgMult;
            this.subscreen = subscreen;
            this.env = env;
        }
    }

    private static final Map<String, Entry> ENTRIES = new HashMap<>();

    static {
        // Tuned titles (res_scale / upscaler / lsfg / env / subscreen)
        ENTRIES.put("0100F43008C44000", new Entry("zh-Hans", "0.67", "sgsr1", null, 0, null, "TU_DEBUG=nolrz"));                 // Pokemon Legends: Z-A
        ENTRIES.put("01004AB00A260000", new Entry("zh-Hans", null, null, null, 0, null,
                "DM_VK_ENC=0", "PN_LOCK_SPIN=30", "DM_QOS_MAP=1", "DM_VK_ADPF=0"));                                               // Dark Souls Remastered
        ENTRIES.put("01004B10157F2000", new Entry("zh-Hans", null, null, null, 0, null,
                "DM_VK_OCCLUSION=0", "DM_VK_CHUNK_PASS=0"));                                                                       // Persona 5 Royal (Asia)
        ENTRIES.put("01004D300C5AE000", new Entry("zh-Hans", null, null, null, 0, null, "DM_VK_ENC=0"));                           // Kirby and the Forgotten Land
        ENTRIES.put("01006C5015E84000", new Entry("zh-Hans", "0.67", null, null, 0, null));                                        // Disco Elysium
        ENTRIES.put("01001E9023920000", new Entry("zh-Hans", "0.75", "bilinear", null, 0, null));                                  // Trails in the Sky 1st Chapter
        ENTRIES.put("0100B1300FF08000", new Entry("ja", null, "bilinear", null, 0, "854x480", "PN_LOCK_SPIN=50"));                 // The Wonderful 101
        ENTRIES.put("0100BC4010896000", new Entry("zh-Hant", null, null, Boolean.TRUE, 2, null));                                  // Catherine: Full Body
        ENTRIES.put("0100C11009378000", new Entry("zh-Hant", null, null, Boolean.TRUE, 2, null));                                  // Valkyria Chronicles 4
        ENTRIES.put("010043D00BA32000", new Entry("zh-Hant", null, null, null, 0, null));                                          // Yomawari: The Long Night Collection

        // Language defaults from per-game branches
        for (String id : new String[]{
                "0100000000010000", "010013C00E930000", "010015100B514000", "01001C500E72E000",
                "010027F017B12000", "010037A01F96C000", "01003DC0144B6000", "010054B01AD92000",
                "010056E00853A000", "0100633007D48000", "01007010157B4000", "010072000BD32000",
                "010076F0049A2000", "01007730185E4000", "01007960049A0000", "010082F015576000",
                "010099A00BC1E000", "01009D901BC56000", "0100A3501946E000", "0100A3900C3E2000",
                "0100A5C00D162000", "0100C1F0051B6000", "0100C29017106000", "0100DCA0064A6000",
                "0100FC60185AE000"
        }) {
            ENTRIES.put(id, new Entry("zh-Hans", null, null, null, 0, null));
        }
        ENTRIES.put("0100B3701E718000", new Entry("zh-Hant", null, null, null, 0, null));
        ENTRIES.put("0100DD301A686000", new Entry("zh-Hant", null, null, null, 0, null));
        ENTRIES.put("010043B013C5C000", new Entry("ja", null, null, null, 0, null));
        ENTRIES.put("0100C6F01C4F8001", new Entry("ja", null, null, null, 0, null));
        ENTRIES.put("010028600EBDA000", new Entry("en-US", null, null, null, 0, null));
        ENTRIES.put("0100317014B7C000", new Entry("en-US", null, null, null, 0, null));
    }

    private GameDefaults() {}

    static void seed(Context c, String titleId, File game) {
        if (titleId == null || titleId.isEmpty()) return;
        // Preserve existing <gameDir>/save (or <nupParent>/save) when no custom save folder has been picked yet.
        if (game != null && Prefs.folder(c, "save_" + titleId) == null) {
            String sf = dev.peanuts.PeanutsPrefs.saveDir(c);
            if (sf == null || sf.isEmpty()) {
                File base = game.isDirectory() ? game : game.getParentFile();
                if (base != null) {
                    File existing = new File(base, "save");
                    String[] list = existing.isDirectory() ? existing.list() : null;
                    if (list != null && list.length > 0) {
                        Prefs.folder(c, "save_" + titleId, existing.getPath());
                    }
                }
            }
        }
        Entry e = ENTRIES.get(titleId);
        if (e == null) return;
        SharedPreferences prefs = Prefs.of(c);
        if (e.language != null && Arrays.asList(GameLanguage.CODES).contains(e.language)) {
            String marker = "auto_language_seeded@" + titleId;
            if (!prefs.getBoolean(marker, false)) {
                if (Prefs.gameLang(c, titleId) == null) Prefs.gameLang(c, titleId, e.language);
                prefs.edit().putBoolean(marker, true).commit();
            }
        }
        if (e.resScale != null) {
            Integer rs = ResScale.codeOf(e.resScale);
            if (rs != null) {
                String rsMarker = "auto_res_scale_seeded@" + titleId;
                if (!prefs.getBoolean(rsMarker, false)) {
                    if (!ResScale.own(c, titleId)) ResScale.set(c, titleId, rs);
                    prefs.edit().putBoolean(rsMarker, true).commit();
                }
            }
        }
        if (e.lsfg != null) {
            String lsfgMarker = "auto_lsfg_seeded@" + titleId;
            if (!prefs.getBoolean(lsfgMarker, false)) {
                SharedPreferences.Editor ed = prefs.edit().putBoolean(lsfgMarker, true);
                if (!prefs.contains("lsfg")) ed.putBoolean("lsfg", e.lsfg);
                if ((e.lsfgMult == 2 || e.lsfgMult == 3 || e.lsfgMult == 4) && !prefs.contains("lsfg_mult")) {
                    ed.putInt("lsfg_mult", e.lsfgMult);
                }
                ed.commit();
            }
        }
        if (e.upscaler != null) {
            int upMode = Recommend.index(Recommend.UPSCALERS, e.upscaler);
            if (upMode >= 0) {
                String upMarker = "auto_upscaler_seeded@" + titleId;
                if (!prefs.getBoolean(upMarker, false)) {
                    if (!GameUpscaler.ownMode(c, titleId)) GameUpscaler.mode(c, titleId, upMode);
                    prefs.edit().putBoolean(upMarker, true).commit();
                }
            }
        }
    }

    static List<String> extraEnv(String titleId) {
        Entry e = titleId != null ? ENTRIES.get(titleId) : null;
        if (e == null || e.env == null || e.env.length == 0) return Collections.emptyList();
        return new ArrayList<>(Arrays.asList(e.env));
    }

    static String subscreen(String titleId) {
        Entry e = titleId != null ? ENTRIES.get(titleId) : null;
        return e != null && e.subscreen != null ? e.subscreen : "";
    }
}
