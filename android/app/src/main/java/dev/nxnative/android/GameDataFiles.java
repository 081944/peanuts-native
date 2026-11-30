package dev.nxnative.android;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Locale;

/** One layout for every APK. No Android dependencies; never removes a source or replaces an existing destination. */
final class GameDataFiles {
    private GameDataFiles() {}

    static File home(File game, String id) {
        String n = game.getName().toLowerCase(Locale.ROOT);
        return game.isFile() || n.endsWith(".nup") || n.endsWith(".nsp")
                ? new File(game.getAbsoluteFile().getParentFile(), id + "-work") : game;
    }
    static File data(File game, String id) { return new File(home(game, id), ".banana"); }
    static File logs(File game, String id) { return new File(data(game, id), "logs"); }
    static File cache(File game, String id) { return new File(data(game, id), "cache"); }

    static File directory(File f) throws IOException {
        if (!f.isDirectory() && !f.mkdirs()) throw new IOException("Cannot create game data folder: " + f);
        return f;
    }

    /** Copy old cache/log files only once. Incomplete copies never receive the finished destination's name. */
    static void copyMissing(File source, File target) throws IOException {
        Path from = source.toPath(), to = target.toPath();
        if (Files.isSymbolicLink(from) || !source.exists()) return;
        if (source.getCanonicalFile().equals(target.getCanonicalFile())) return;
        if (source.isDirectory()) {
            directory(target);
            File[] children = source.listFiles();
            if (children == null) throw new IOException("Cannot list legacy data: " + source);
            for (File child : children) copyMissing(child, new File(target, child.getName()));
        } else if (!target.exists()) {
            directory(target.getParentFile());
            Path partial = Files.createTempFile(target.getParentFile().toPath(), ".migrate-", ".tmp");
            try {
                Files.copy(from, partial, java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                // Another process may have finished first; it owns the completed file.
                if (!target.exists()) {
                    try { Files.move(partial, to); }
                    catch (java.nio.file.FileAlreadyExistsException ignored) { /* completed elsewhere */ }
                }
            } finally { Files.deleteIfExists(partial); }
        }
    }
}
