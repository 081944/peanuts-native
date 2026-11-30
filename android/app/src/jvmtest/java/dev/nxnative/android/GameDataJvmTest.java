package dev.nxnative.android;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** Real filesystem tests: typed migration, independent writers, reinstall, corrupt-file preservation and cleanup boundaries. */
public final class GameDataJvmTest {
    private static final String ID = "01002A000CD48000";
    private static void check(boolean ok, String what) { if (!ok) throw new AssertionError(what); }
    private static void put(File file, String text) throws IOException {
        GameDataFiles.directory(file.getParentFile()); Files.write(file.toPath(), text.getBytes(StandardCharsets.UTF_8));
    }
    private static String text(File file) throws IOException { return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8); }
    private static GameSettingsFile fresh(File root) { return new GameSettingsFile(root, ID, Map.of()); }

    public static void main(String[] args) throws Exception {
        File game = new File(args[0], "game"), data = GameDataFiles.data(game, ID);
        if (args.length > 1) {
            for (int i = 0; i < 35; i++) fresh(data).update("launcher", Map.of(args[1], i), Set.of(), false);
            return;
        }
        GameDataFiles.directory(game);
        check(data.equals(new File(game, ".banana")), "folder layout");
        File archive = new File(args[0], "missing.nup");
        check(GameDataFiles.home(archive, ID).equals(new File(archive.getParentFile(), ID + "-work")), "archive layout even when missing");
        Map<String, Object> old = new HashMap<>();
        old.put("driver", "Turnip"); old.put("on", true); old.put("count", 17); old.put("clock", Long.MAX_VALUE);
        old.put("scale", 0.75f); old.put("set", new HashSet<>(List.of("one", "two")));
        GameSettingsFile first = new GameSettingsFile(data, ID, Map.of("launcher", old));
        check(first.read("launcher").equals(old), "all preference types migrated exactly");
        GameSettingsFile reinstall = new GameSettingsFile(data, ID, Map.of("launcher", Map.of("driver", "wrong", "extra", 1)));
        check(reinstall.read("launcher").equals(old), "existing game settings win over a new APK's private data");
        first.update("launcher", Map.of("count", 31), Set.of("driver"), false);
        check(!reinstall.read("launcher").containsKey("driver") && reinstall.read("launcher").get("count").equals(31), "removed settings never replay the legacy source");
        first.update("touch_controls", Map.of("mode", 2), Set.of(), false);
        check(reinstall.read("touch_controls").get("mode").equals(2), "controls share the same portable file");
        String java = new File(System.getProperty("java.home"), "bin/java").getPath();
        Process a = new ProcessBuilder(java, "-cp", System.getProperty("java.class.path"), GameDataJvmTest.class.getName(), args[0], "writer_a").inheritIO().start();
        Process b = new ProcessBuilder(java, "-cp", System.getProperty("java.class.path"), GameDataJvmTest.class.getName(), args[0], "writer_b").inheritIO().start();
        check(a.waitFor() == 0 && b.waitFor() == 0, "independent processes finish");
        Map<String, Object> concurrent = reinstall.read("launcher");
        check(concurrent.get("writer_a").equals(34) && concurrent.get("writer_b").equals(34) && concurrent.get("count").equals(31), "read-modify-write keeps other writers' values");
        check(reinstall.read("touch_controls").get("mode").equals(2), "other namespace survives concurrent updates");
        GameSettingsFile otherProgram = new GameSettingsFile(data, "01002A000CD48001", Map.of("launcher", Map.of("program", 1)));
        check(otherProgram.read("launcher").get("program").equals(1), "programs in one dump share the file with separate scopes");
        check(reinstall.read("launcher").get("count").equals(31), "program scopes never share cached preference maps");
        File secondGame = new File(args[0], "second"), secondData = GameDataFiles.data(secondGame, ID);
        fresh(secondData).update("launcher", Map.of("count", 9), Set.of(), false);
        check(reinstall.read("launcher").get("count").equals(31), "separate game folders remain independent");

        File source = new File(args[0], "legacy/cache.bin"), destination = new File(data, "cache/temp/cache.bin");
        put(source, "OLD"); GameDataFiles.copyMissing(source, destination);
        check(text(destination).equals("OLD") && source.isFile(), "legacy cache copied with source retained");
        put(destination, "NEW"); GameDataFiles.copyMissing(source, destination);
        check(text(destination).equals("NEW"), "migration cannot overwrite newer data");
        File save = new File(game, "save/progress.bin"); put(save, "SAVE");
        put(new File(data, "logs/" + ID + "-20260101-000000.log"), "old log");
        put(new File(data, "logs/" + ID + "-20260102-000000.log"), "new log");
        File marker = new File(data, ".runtime-migrated"); put(marker, "done");
        StorageScan.Roots roots = new StorageScan.Roots(null, null, null, null).portable(data).save(save.getParentFile());
        check(StorageScan.refuse(roots, first.file) != null && StorageScan.refuse(roots, data) != null && StorageScan.refuse(roots, marker) != null, "cleanup refuses settings, root and migration records");
        List<StorageScan.Item> items = StorageScan.scan(roots, List.of(), "", null);
        check(items.size() == 2, "cleanup offers cache and old log only");
        StorageScan.Result result = StorageScan.delete(roots, items);
        check(result.problems.isEmpty() && !destination.exists(), "cache can be cleaned");
        check(text(save).equals("SAVE") && first.file.isFile() && marker.isFile(), "save and settings survive cache cleanup");
        check(new File(data, "logs/" + ID + "-20260102-000000.log").isFile(), "newest log survives cleanup");
        put(first.file, "{broken");
        try { reinstall.update("launcher", Map.of("bad", true), Set.of(), false); throw new AssertionError("corrupt settings accepted"); }
        catch (IOException expected) { check(text(first.file).equals("{broken"), "corrupt original preserved"); }
        put(first.file, "{\"version\":2,\"titleId\":\"" + ID + "\"}");
        try { reinstall.read("launcher"); throw new AssertionError("unknown version accepted"); }
        catch (IOException expected) { check(text(first.file).contains("\"version\":2"), "newer schema preserved"); }
        System.out.println("ok game data");
    }
}
