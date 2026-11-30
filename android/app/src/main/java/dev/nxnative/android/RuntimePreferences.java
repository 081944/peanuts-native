package dev.nxnative.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** Routes game settings to .banana/settings.json; library, permissions, keys and device facts remain private. */
public final class RuntimePreferences implements SharedPreferences {
    private static volatile Game active;
    private final Context context;
    private final String namespace;
    private final SharedPreferences legacy;
    private final Set<OnSharedPreferenceChangeListener> listeners = new HashSet<>();
    private static final Set<String> GLOBAL = new HashSet<>(java.util.Arrays.asList(
            "overlay", "window", "rumble", "pin_threads", "pad_first", "pad_map", "rotation_auto", "panel_size", "panel_text", "panel_pad", "panel_hint",
            "gpu_driver", "lang", "time_override", "tester_rows", "ram_saver", "vk_pso_async", "vk_classic_rp", "vk_skip_layers", "gpu_ts", "vk_instance"));

    private RuntimePreferences(Context c, String name, SharedPreferences base) { context = c.getApplicationContext(); namespace = name; legacy = base; }

    @SuppressWarnings("deprecation")
    public static SharedPreferences open(Context c, String name) {
        SharedPreferences base = c.getSharedPreferences(name, Context.MODE_MULTI_PROCESS);
        return name.equals("launcher") || name.equals("touch_controls") || name.equals("peanuts_panel") ? new RuntimePreferences(c, name, base) : base;
    }

    /** Called before the game's controls, driver or launch settings are read. Never activates a different game in the launcher process. */
    static void activate(Context c, String id, File game) { active = new Game(id, id, game.getPath(), ""); }

    static File gameFile(Context c, String id) {
        if (active != null && active.titleId.equalsIgnoreCase(id)) return new File(active.gameDir);
        Game found = null;
        for (Game g : Game.load(c)) if (g.titleId.equalsIgnoreCase(id) && (found == null || g.used > found.used)) found = g;
        return found == null ? null : new File(found.gameDir);
    }

    private static String owner(String key) {
        int at = key.lastIndexOf('@');
        if (at >= 0 && key.substring(at + 1).matches("[0-9A-Fa-f]{16}")) return key.substring(at + 1);
        for (String prefix : new String[] {"folder_save_", "folder_pack_"})
            if (key.startsWith(prefix) && key.substring(prefix.length()).matches("[0-9A-Fa-f]{16}")) return key.substring(prefix.length());
        return null;
    }
    private static boolean global(String name, String key) {
        return !name.equals("launcher") || GLOBAL.contains(key) || key.startsWith("overlay_") || key.startsWith("adv:") && owner(key) == null;
    }
    private static boolean belongs(String name, String key, String id) {
        String own = owner(key);
        return name.equals("launcher") ? id.equalsIgnoreCase(own) || global(name, key) : true;
    }
    private Game target(String key, List<Game> games) {
        String id = namespace.equals("launcher") ? owner(key) : null;
        if (id != null) {
            if (active != null && active.titleId.equalsIgnoreCase(id)) return active;
            Game found = null;
            for (Game g : games) if (g.titleId.equalsIgnoreCase(id) && (found == null || g.used > found.used)) found = g;
            return found;
        }
        if (!global(namespace, key)) return null;
        return active != null ? active : games.size() == 1 ? games.get(0) : null;
    }

    @SuppressWarnings("deprecation")
    private static GameSettingsFile store(Context c, Game g) {
        Map<String, Map<String, ?>> seed = new LinkedHashMap<>();
        for (String ns : new String[] {"launcher", "touch_controls", "peanuts_panel"}) {
            Map<String, Object> values = new HashMap<>();
            for (Map.Entry<String, ?> e : c.getSharedPreferences(ns, Context.MODE_MULTI_PROCESS).getAll().entrySet())
                if (belongs(ns, e.getKey(), g.titleId)) values.put(e.getKey(), e.getValue());
            seed.put(ns, values);
        }
        return new GameSettingsFile(GameDataFiles.data(new File(g.gameDir), g.titleId), g.titleId, seed);
    }

    /** Validates/migrates settings and runtime files before opening saves. Sources are retained. */
    static void prepare(Context c, File game, String id) throws IOException {
        Game g = new Game(id, id, game.getPath(), "");
        store(c, g).read("launcher");
        File data = GameDataFiles.data(game, id);
        GameDataFiles.directory(GameDataFiles.logs(game, id));
        GameDataFiles.directory(GameDataFiles.cache(game, id));
        File marker = new File(data, ".runtime-migrated");
        // One copy per destination, under the same cross-process lock as the settings migration.
        synchronized (RuntimePreferences.class) {
            try (java.io.RandomAccessFile f = new java.io.RandomAccessFile(new File(data, ".migration.lock"), "rw");
                 java.nio.channels.FileLock held = f.getChannel().lock()) {
                if (!held.isValid()) throw new IOException("Cannot lock game data migration");
                if (marker.exists()) return;
                File old = AppStorage.root(c);
                GameDataFiles.copyMissing(new File(old, "temp/" + id), new File(GameDataFiles.cache(game, id), "temp"));
                File[] logs = new File(old, "logs").listFiles((d, n) -> n.startsWith(id + "-") && (n.endsWith(".log") || n.endsWith(LogProvider.DIGEST)));
                if (logs != null) for (File log : logs) GameDataFiles.copyMissing(log, new File(GameDataFiles.logs(game, id), log.getName()));
                try (java.io.FileOutputStream out = new java.io.FileOutputStream(marker)) { out.write(1); out.getFD().sync(); }
            }
        }
    }

    private Map<String, Object> values() {
        Map<String, Object> out = new HashMap<>(legacy.getAll());
        List<Game> games = Game.load(context);
        if (active != null && games.stream().noneMatch(g -> g.titleId.equals(active.titleId))) { games = new ArrayList<>(games); games.add(active); }
        for (Game g : games) {
            try {
                Map<String, Object> saved = store(context, g).read(namespace);
                final List<Game> choices = games;
                // A missing key in an existing file is a deletion, not a reason to replay the old private value.
                out.keySet().removeIf(k -> { Game t = target(k, choices); return t != null && t.gameDir.equals(g.gameDir); });
                for (Map.Entry<String, Object> e : saved.entrySet()) {
                    Game t = target(e.getKey(), choices);
                    if (t != null && t.gameDir.equals(g.gameDir)) out.put(e.getKey(), e.getValue());
                }
            } catch (IOException e) { Log.w("nxnative", "Game settings unavailable: " + e.getMessage()); }
        }
        return out;
    }

    @Override public Map<String, ?> getAll() { return values(); }
    private Object value(String key) {
        Game g = target(key, Game.load(context));
        if (g == null) return legacy.getAll().get(key);
        try { return store(context, g).read(namespace).get(key); }
        catch (IOException e) { Log.w("nxnative", "Game settings unavailable: " + e.getMessage()); return legacy.getAll().get(key); }
    }
    @Override public boolean contains(String key) { return value(key) != null; }
    @Override public String getString(String k, String d) { Object v = value(k); return v == null ? d : (String) v; }
    @SuppressWarnings("unchecked")
    @Override public Set<String> getStringSet(String k, Set<String> d) { Object v = value(k); return v == null ? d : new HashSet<>((Set<String>) v); }
    @Override public int getInt(String k, int d) { Object v = value(k); return v == null ? d : (Integer) v; }
    @Override public long getLong(String k, long d) { Object v = value(k); return v == null ? d : (Long) v; }
    @Override public float getFloat(String k, float d) { Object v = value(k); return v == null ? d : (Float) v; }
    @Override public boolean getBoolean(String k, boolean d) { Object v = value(k); return v == null ? d : (Boolean) v; }
    @Override public void registerOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener listener) { synchronized (listeners) { listeners.add(listener); } }
    @Override public void unregisterOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener listener) { synchronized (listeners) { listeners.remove(listener); } }
    @Override public Editor edit() { return new Edit(); }

    private final class Edit implements Editor {
        private final Map<String, Object> changes = new LinkedHashMap<>();
        private boolean clear;
        private Editor put(String k, Object v) { changes.put(k, v); return this; }
        @Override public Editor putString(String k, String v) { return put(k, v); }
        @Override public Editor putStringSet(String k, Set<String> v) { return put(k, v == null ? null : new HashSet<>(v)); }
        @Override public Editor putInt(String k, int v) { return put(k, v); }
        @Override public Editor putLong(String k, long v) { return put(k, v); }
        @Override public Editor putFloat(String k, float v) { return put(k, v); }
        @Override public Editor putBoolean(String k, boolean v) { return put(k, v); }
        @Override public Editor remove(String k) { return put(k, null); }
        @Override public Editor clear() { clear = true; return this; }
        @Override public void apply() { commit(); } // durable before a game process can stop
        @Override public boolean commit() {
            Map<String, Object> pending = new LinkedHashMap<>();
            if (clear) for (String key : values().keySet()) pending.put(key, null);
            pending.putAll(changes);
            List<Game> games = Game.load(context);
            Map<Game, Map<String, Object>> byGame = new LinkedHashMap<>();
            SharedPreferences.Editor privateEdit = legacy.edit(); boolean privateChanged = false;
            for (Map.Entry<String, Object> e : pending.entrySet()) {
                Game g = target(e.getKey(), games);
                if (g != null) byGame.computeIfAbsent(g, x -> new LinkedHashMap<>()).put(e.getKey(), e.getValue());
                else {
                    privateChanged = true; putPrivate(privateEdit, e.getKey(), e.getValue());
                    // Changing an app-wide runtime default updates each game's stored default; its explicit @title overrides still win.
                    if (global(namespace, e.getKey())) for (Game known : games)
                        byGame.computeIfAbsent(known, x -> new LinkedHashMap<>()).put(e.getKey(), e.getValue());
                }
            }
            try {
                for (Map.Entry<Game, Map<String, Object>> item : byGame.entrySet()) {
                    Map<String, Object> set = new LinkedHashMap<>(); Set<String> remove = new HashSet<>();
                    for (Map.Entry<String, Object> e : item.getValue().entrySet()) {
                        if (e.getValue() == null) remove.add(e.getKey()); else set.put(e.getKey(), e.getValue());
                    }
                    store(context, item.getKey()).update(namespace, set, remove, false);
                }
            } catch (IOException e) {
                Log.e("nxnative", "Cannot save game settings: " + e.getMessage());
                new android.os.Handler(android.os.Looper.getMainLooper()).post(() -> android.widget.Toast.makeText(context, "Cannot save game settings: " + e.getMessage(), android.widget.Toast.LENGTH_LONG).show());
                return false;
            }
            if (privateChanged && !privateEdit.commit()) return false;
            List<OnSharedPreferenceChangeListener> notify; synchronized (listeners) { notify = new ArrayList<>(listeners); }
            for (String key : pending.keySet()) for (OnSharedPreferenceChangeListener listener : notify) listener.onSharedPreferenceChanged(RuntimePreferences.this, key);
            return true;
        }
    }

    @SuppressWarnings("unchecked")
    private static void putPrivate(SharedPreferences.Editor e, String k, Object v) {
        if (v == null) e.remove(k); else if (v instanceof String) e.putString(k, (String) v);
        else if (v instanceof Boolean) e.putBoolean(k, (Boolean) v); else if (v instanceof Integer) e.putInt(k, (Integer) v);
        else if (v instanceof Long) e.putLong(k, (Long) v); else if (v instanceof Float) e.putFloat(k, (Float) v);
        else if (v instanceof Set) e.putStringSet(k, (Set<String>) v);
    }
}
