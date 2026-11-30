package dev.nxnative.android;

import android.content.Context;
import android.os.Build;
import org.json.JSONObject;
import java.io.File;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** Installs the APK's pinned driver off the UI thread, before a Vulkan probe or game start. */
final class BundledDriver {
    private BundledDriver() {}
    private static volatile boolean ready;
    private static volatile String directory;

    static boolean supported() { return BundledDriverPolicy.supported(Build.SOC_MODEL); }
    static String defaultDirectory() { return supported() ? directory : null; }

    static synchronized void prepare(Context c) throws Exception {
        if (ready || !supported()) return;
        JSONObject pin;
        try (InputStream in = c.getAssets().open("drivers/bundled-driver.json")) {
            pin = new JSONObject(new String(Streams.readAll(in), StandardCharsets.UTF_8));
        }
        String name = pin.getString("directory"), hash = pin.getString("sha256");
        File root = GpuDriver.root(c);
        if (!root.isDirectory() && !root.mkdirs()) throw new java.io.IOException("Cannot create GPU driver folder");
        // The launcher and :game/:readiness may start together. DriverZip's lock is process-local.
        try (RandomAccessFile lock = new RandomAccessFile(new File(root, ".bundled.lock"), "rw");
             FileLock held = lock.getChannel().lock()) {
            File installed = new File(root, name), stamp = new File(installed, ".bundled-sha256");
            File library = new File(installed, pin.getString("library"));
            boolean current = library.isFile() && library.length() == pin.getLong("librarySize")
                    && new File(installed, "meta.json").isFile() && stamp.isFile()
                    && new String(Files.readAllBytes(stamp.toPath()), StandardCharsets.UTF_8).equals(hash);
            if (!current) {
                try (InputStream in = c.getAssets().open("drivers/turnip.zip")) {
                    GpuDriver.Info got = GpuDriver.install(c, in, "bundled-turnip");
                    if (!got.dir.getName().equals(name)) throw new java.io.IOException("Unexpected bundled GPU driver name");
                }
                Files.write(stamp.toPath(), hash.getBytes(StandardCharsets.UTF_8));
            }
        }
        directory = name;
        ready = true;
    }
}
