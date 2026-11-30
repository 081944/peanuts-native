package dev.nxnative.android;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.Map;
import java.util.Set;

/** Typed, versioned settings beside the game, shared by launcher/game processes and by APKs. */
final class GameSettingsFile {
    private static final Object LOCK = new Object();
    private static final Map<String, Cached> CACHE = new HashMap<>();
    private static final class Cached {
        final Object inode; final long size; final java.nio.file.attribute.FileTime time;
        final Map<String, Object> values;
        Cached(java.nio.file.attribute.BasicFileAttributes a, Map<String, Object> v) { inode = a.fileKey(); size = a.size(); time = a.lastModifiedTime(); values = v; }
        boolean matches(java.nio.file.attribute.BasicFileAttributes a) { return inode != null && inode.equals(a.fileKey()) && size == a.size() && time.equals(a.lastModifiedTime()); }
    }
    final File file;
    private final String title;
    private final Map<String, Map<String, ?>> seed;

    GameSettingsFile(File data, String title, Map<String, Map<String, ?>> seed) {
        file = new File(data, "settings.json"); this.title = title; this.seed = seed;
    }

    private interface Access<T> { T run(JSONObject root) throws IOException, JSONException; }
    @SuppressWarnings("try")
    private <T> T locked(Access<T> access) throws IOException {
        synchronized (LOCK) {
            GameDataFiles.directory(file.getParentFile());
            try (RandomAccessFile lock = new RandomAccessFile(new File(file.getParentFile(), ".settings.lock"), "rw");
                 FileLock held = lock.getChannel().lock()) {
                JSONObject root;
                if (file.exists()) {
                    root = new JSONObject(new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8));
                    if (root.getInt("version") != 1)
                        throw new IOException("Unsupported game settings: " + file);
                } else {
                    root = new JSONObject().put("version", 1).put("games", new JSONObject());
                }
                JSONObject games = root.getJSONObject("games");
                if (!games.has(title)) {
                    JSONObject game = new JSONObject();
                    for (Map.Entry<String, Map<String, ?>> ns : seed.entrySet()) {
                        JSONObject values = new JSONObject();
                        for (Map.Entry<String, ?> entry : ns.getValue().entrySet()) values.put(entry.getKey(), encode(entry.getValue()));
                        game.put(ns.getKey(), values);
                    }
                    games.put(title, game);
                    write(root);
                }
                return access.run(root);
            } catch (JSONException | IllegalArgumentException e) {
                throw new IOException("Cannot read game settings " + file + ": " + e.getMessage(), e);
            }
        }
    }

    Map<String, Object> read(String namespace) throws IOException {
        synchronized (LOCK) {
            String key = file.getAbsolutePath() + ":" + title + ":" + namespace;
            if (file.isFile()) {
                java.nio.file.attribute.BasicFileAttributes attrs = Files.readAttributes(file.toPath(), java.nio.file.attribute.BasicFileAttributes.class);
                Cached cached = CACHE.get(key);
                if (cached != null && cached.matches(attrs)) return new HashMap<>(cached.values);
            }
            // Capture attributes while holding the file lock: a writer cannot associate a newer inode with older values.
            return locked(root -> {
            Map<String, Object> out = new HashMap<>();
            JSONObject game = root.getJSONObject("games").getJSONObject(title);
            JSONObject ns = game.has(namespace) ? game.getJSONObject(namespace) : null;
            if (ns != null) for (Iterator<String> i = ns.keys(); i.hasNext();) { String k = i.next(); out.put(k, decode(ns.getJSONObject(k))); }
            CACHE.put(key, new Cached(Files.readAttributes(file.toPath(), java.nio.file.attribute.BasicFileAttributes.class), new HashMap<>(out)));
            return out;
            });
        }
    }

    void update(String namespace, Map<String, ?> changes, Set<String> remove, boolean clear) throws IOException {
        locked(root -> {
            JSONObject game = root.getJSONObject("games").getJSONObject(title);
            JSONObject ns = clear || !game.has(namespace) ? new JSONObject() : game.getJSONObject(namespace);
            if (ns == null) ns = new JSONObject();
            for (String k : remove) ns.remove(k);
            for (Map.Entry<String, ?> e : changes.entrySet()) ns.put(e.getKey(), encode(e.getValue()));
            game.put(namespace, ns); write(root); return null;
        });
    }

    private void write(JSONObject root) throws IOException, JSONException {
        CACHE.keySet().removeIf(k -> k.startsWith(file.getAbsolutePath() + ":"));
        File temp = File.createTempFile(".settings-", ".tmp", file.getParentFile());
        try {
            try (FileOutputStream out = new FileOutputStream(temp)) {
                out.write((root.toString(2) + "\n").getBytes(StandardCharsets.UTF_8)); out.getFD().sync();
            }
            try { Files.move(temp.toPath(), file.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING); }
            catch (AtomicMoveNotSupportedException e) { Files.move(temp.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING); }
        } finally { Files.deleteIfExists(temp.toPath()); }
    }

    private static JSONObject encode(Object v) throws JSONException {
        String type = v instanceof String ? "string" : v instanceof Boolean ? "boolean" : v instanceof Integer ? "int"
                : v instanceof Long ? "long" : v instanceof Float ? "float" : v instanceof Set ? "set" : "";
        if (type.isEmpty()) throw new IllegalArgumentException("Unsupported preference value");
        return new JSONObject().put("type", type).put("value", v instanceof Set ? new JSONArray((Set<?>) v) : v.toString());
    }

    private static Object decode(JSONObject o) throws JSONException {
        String type = o.getString("type");
        if (type.equals("set")) {
            JSONArray a = o.getJSONArray("value"); Set<String> set = new HashSet<>();
            for (int i = 0; i < a.length(); i++) set.add(a.getString(i));
            return java.util.Collections.unmodifiableSet(set);
        }
        String v = o.getString("value");
        switch (type) {
            case "string": return v;
            case "boolean": if (!v.equals("true") && !v.equals("false")) throw new IllegalArgumentException("Invalid boolean"); return Boolean.valueOf(v);
            case "int": return Integer.valueOf(v);
            case "long": return Long.valueOf(v);
            case "float": return Float.valueOf(v);
            default: throw new IllegalArgumentException("Unknown preference type: " + type);
        }
    }
}
