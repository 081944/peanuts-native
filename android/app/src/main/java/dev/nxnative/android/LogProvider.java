package dev.nxnative.android;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.util.Arrays;
import java.util.Comparator;
import java.util.ArrayList;
import java.util.List;

/** Game-local run logs and their digests, with legacy log lookup; read-only sharing never accepts an arbitrary path. */
public final class LogProvider extends ContentProvider {
    static final String AUTHORITY = BuildConfig.APPLICATION_ID + ".logs";
    /** The suffix of a run log's digest (<log name without .log>.digest.txt) */
    static final String DIGEST = ".digest.txt";

    static File dir(Context c) {
        File d = new File(c.getExternalFilesDir(null), "logs");
        d.mkdirs();
        return d;
    }

    static File dir(Context c, String titleId) {
        File game = RuntimePreferences.gameFile(c, titleId);
        if (game == null) return dir(c);
        File d = GameDataFiles.logs(game, titleId);
        d.mkdirs();
        return d;
    }

    private static List<File> dirs(Context c) {
        List<File> dirs = new ArrayList<>();
        for (Game g : Game.load(c)) {
            File d = GameDataFiles.logs(new File(g.gameDir), g.titleId);
            if (!dirs.contains(d)) dirs.add(d);
        }
        dirs.add(dir(c));
        return dirs;
    }

    static File find(Context c, String name) {
        if (name == null || name.contains("/") || name.contains("\\") || !(name.endsWith(".log") || name.endsWith(DIGEST))) return null;
        for (File d : dirs(c)) { File f = new File(d, name); if (f.isFile()) return f; }
        return null;
    }

    /** The newest run log, or null */
    static File newest(Context c) { return newest(c, null); }

    /** The newest run log of one game (<title ID>-<time>.log), or of any run when titleId is null; null when there is none */
    static File newest(Context c, String titleId) {
        List<File> logs = new ArrayList<>();
        for (File dir : dirs(c)) {
            File[] files = dir.listFiles((d, n) -> n.endsWith(".log") && (titleId == null || n.startsWith(titleId + "-")));
            if (files != null) logs.addAll(Arrays.asList(files));
        }
        return logs.stream().max(Comparator.comparingLong(File::lastModified)).orElse(null);
    }

    static Uri uri(File log) { return Uri.parse("content://" + AUTHORITY + "/" + Uri.encode(log.getName())); }

    private File file(Uri uri) throws FileNotFoundException {
        String n = uri.getLastPathSegment();
        File f = find(getContext(), n);
        if (f == null) throw new FileNotFoundException(String.valueOf(uri));
        return f;
    }

    @Override public boolean onCreate() { return true; }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) throw new SecurityException("logs are read-only");
        return ParcelFileDescriptor.open(file(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] args, String sort) {
        File f;
        try { f = file(uri); } catch (FileNotFoundException e) { return null; }
        MatrixCursor c = new MatrixCursor(new String[] {OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE});
        c.addRow(new Object[] {f.getName(), f.length()});
        return c;
    }

    @Override public String getType(Uri uri) { return "text/plain"; }
    @Override public Uri insert(Uri uri, ContentValues v) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String s, String[] a) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues v, String s, String[] a) { throw new UnsupportedOperationException(); }
}
