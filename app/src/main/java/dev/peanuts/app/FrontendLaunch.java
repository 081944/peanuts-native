package dev.peanuts.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.widget.Toast;

import java.io.File;
import java.io.IOException;
import java.util.List;

/**
 * The entry point for emulator frontends (FRONTENDS.md), reached by the exported alias <application ID>.Launch: an ACTION_VIEW of a game (a .nup, or a game
 * folder) by a file:// or content:// URI, or the extras {@code game} (a path) or {@code title_id} (a game already on Home). Draws nothing of its own.
 * <p>
 * A game whose card and pack are ready to play starts at once (its card is added first when the frontend's file is new and its pack is found and fits), and when
 * it stops the frontend comes back (GameActivity's "frontend" extra). Anything that needs the user (no pack, Prepare, shaders to make or update, a pack that does
 * not fit, All files access) goes to Home with the game, which asks as it does for a picked game. A frontend never chooses the pack or the save folder: those
 * extras stay adb's (MainActivity.fromIntent).
 */
public final class FrontendLaunch extends Activity {
    private String launchVariant;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (saved != null) { finish(); return; }   // recreated after it handed the game on
        Intent i = getIntent();
        launchVariant = i.getStringExtra("variant");
        String tid = Frontend.titleId(i.getStringExtra("title_id"));
        if (tid == null) {
            tid = dev.peanuts.launch.FrontendFolder.titleIdOf(this, i);   // an entry of the Frontend folder (<name> [<title ID>].nutshell) starts as its title ID, as a shortcut (#475)
            if (tid != null && (launchVariant == null || launchVariant.isEmpty())) launchVariant = nutshellVariant(i);
        }
        Game pg = tid == null ? pickedGame(i) : null;   // a .nup used where it is, named by its document or by a path the app cannot open
        if (pg != null) { byGame(pg); return; }
        // PEANUTS begin: a pointer file (a custom Cocoon player, as Cocoon's .dpt for Vita) names the game in a few bytes, so a frontend can list a game whose
        // folder stays where it is: "[peanuts_title_id] <16 hex>" is a card on Home, "[peanuts_game] <path>" the game itself
        String path = tid == null ? pathOf(i) : null;
        String[] ptr = path == null ? null : pointer(new File(Frontend.normal(path)));
        if (ptr != null && ptr[0] != null) {
            tid = ptr[0];
            if (ptr.length > 2 && ptr[2] != null && (launchVariant == null || launchVariant.isEmpty())) launchVariant = ptr[2];
        }
        // PEANUTS end
        if (!Environment.isExternalStorageManager() && !copiedGame(tid)) {   // a game copied into the app (GameCopy) needs no All files access
            dev.peanuts.ui.Toasts.makeText(this, "Turn on All files access for " + getString(R.string.app_name) + ", then start the game again.", Toast.LENGTH_LONG).show();
            home(null);
            return;
        }
        if (tid != null) { byTitleId(tid); return; }
        if (path == null) {
            fail(i.getData() != null
                    ? "The frontend sent " + i.getData() + ", which is not a file on this phone's storage by a path the app can read. Set the frontend to send the file's path, or its storage (SAF) URI from the phone's own storage."
                    : "The frontend sent no game: send the .nup (or the game folder) as the intent's data, or the extra \"game\" with its path.");
            return;
        }
        File game = new File(ptr != null ? ptr[1] : Frontend.normal(path));
        if (Nup.wrongCase(game)) { fail(game.getName() + ": rename it so that its name ends in \".nup\" or \".nsp\" (lower case); the game and the tools read only that name."); return; }
        if (!game.exists()) { fail(game + " is not there (the frontend sent " + path + ")."); return; }
        if (!game.canRead()) { fail(game + " cannot be read. Check that All files access is on."); return; }
        new Thread(() -> {
            String id = null, err = null;
            try { id = Pack.playableIdOf(game); } catch (IOException e) { err = e.getMessage(); }   // a .nup's TOC is hashed: off the main thread
            String fid = id, ferr = err;
            Game g = ferr == null ? ready(game, fid) : null;
            runOnUiThread(() -> {
                if (isFinishing()) return;
                if (ferr != null) fail(ferr);
                else if (g != null) play(g);
                else home(game);
            });
        }, "nx-frontend").start();
    }

    /**
     * The card of a .nup used where it is (PickedNup) that the intent names: its document URI as the picker gave it, or a path or URI ending in its file name that
     * the app cannot open itself (no All files access); null when none, or when two picked games have that name
     */
    private Game pickedGame(Intent i) {
        Uri u = i.getData();
        if (u != null && "content".equalsIgnoreCase(u.getScheme()))
            for (Game g : Game.load(this)) if (u.toString().equals(PickedNup.uriOf(this, new File(g.gameDir)))) return g;
        String p = pathOf(i);
        if (p == null && u != null) p = u.getLastPathSegment();
        if (p == null) return null;
        File f = new File(Frontend.normal(p));
        if (Environment.isExternalStorageManager() && f.canRead()) return null;   // a path the app reads: as any game
        return PickedNup.byName(this, f.getName());
    }

    /** Whether the game of this title ID on the list lies in app storage (Copy into the app) */
    private boolean copiedGame(String tid) {
        if (tid == null) return false;
        for (Game g : Game.load(this)) if (g.titleId.equals(tid) && CopyPlan.inApp(AppStorage.root(this), g.gameDir)) return true;
        return false;
    }

    /** The game's path: the intent's data (file://, a storage document, or a provider URI that carries a /storage path), else the extra "game" */
    private String pathOf(Intent i) {
        Uri u = i.getData();
        if (u != null) {
            if ("file".equalsIgnoreCase(u.getScheme())) return Frontend.fileUri(u.toString());
            if ("content".equalsIgnoreCase(u.getScheme())) {
                String p = PathUtil.documentToPath(u);   // ES-DE's %ROMSAF%: a document of a picked tree
                if (p != null) return p;
                p = Frontend.embeddedPath(u.getPath());
                return p != null && new File(Frontend.normal(p)).exists() ? p : null;
            }
            return null;
        }
        String p = i.getStringExtra("game");
        return p != null && p.startsWith("/") ? p : null;
    }

    /** The target of a pointer file (Frontend.pointer), at most 256 bytes read as UTF-8; null when the file is not one */
    private static String[] pointer(File f) {
        if (f == null || !f.isFile() || f.length() > 256) return null;
        byte[] b = new byte[(int) f.length()];
        int n = 0;
        try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
            for (int r; n < b.length && (r = in.read(b, n, b.length - n)) > 0; ) n += r;
        } catch (IOException e) {
            return null;
        }
        return Frontend.pointer(new String(b, 0, n, java.nio.charset.StandardCharsets.UTF_8));
    }

    private static boolean shadersPlayable(File packDir, String id) {
        return Pack.libraryProblem(packDir, id) == null
                || Pack.playableLibrary(packDir, id) != null
                || Pack.legacyLibrary(packDir, id) != null;
    }

    /**
     * The game's card when it can start now: its card (or a new one, saved, when its pack is found), a game this APK has, no save backup or restore working, a pack
     * that reads, is of this title and of this game build (PackCheck.blocking), has a RomFS for it and a playable shader library (this version's, or an older compatible one via Pack.playableLibrary). null: Home asks (launch)
     */
    private Game ready(File game, String id) {
        return ready(game, id, null);
    }

    private Game ready(File game, String id, File hintPack) {
        if (Profile.missing(id, "This game") != null) return null;
        List<Game> list = Game.load(this);
        List<Integer> same = GameList.matches(list, id, game.getPath(), Game.key(game.getPath(), id), Game::key);   // its card: the same file (any spelling), or the same title and build
        Game card = same.isEmpty() ? null : list.get(same.get(0));
        File packDir = card != null ? new File(card.packDir) : hintPack != null ? hintPack : Folders.packFor(this, game, id);
        if (packDir == null || SaveUi.busy(id)) return null;
        Pack p;
        try {
            p = Pack.read(packDir);
            if (!p.titleId.equalsIgnoreCase(id)) return null;
            if (Nup.isNup(game) || DumpLayout.Direct.is(game) ? p.romfsPath(game) == null : p.romfs(game) == null) return null;   // direct NSP/XCI has no romfs/ directory
        } catch (IOException e) {
            return null;
        }
        if (PackCheck.blocking(this, p, game) != null || !shadersPlayable(packDir, id)) return null;
        if (card != null) return card;
        Game g = new Game(id, p.name.isEmpty() ? id : p.name, game.getPath(), packDir.getPath());
        return Game.put(this, g);
    }

    private void byTitleId(String tid) {
        for (Game g : Game.load(this)) {
            if (!g.titleId.equalsIgnoreCase(tid)) continue;
            byGame(g);
            return;
        }
        new Thread(() -> {
            Game found = discoverByTitleId(tid);
            runOnUiThread(() -> {
                if (isFinishing()) return;
                if (found != null) play(found);
                else fail("No game with title ID " + tid + " is on Home. Add it in " + getString(R.string.app_name) + " first, or send the game's file instead.");
            });
        }, "nx-frontend").start();
    }

    /** Looks for a ready game with this title ID in configured game folders (and /sdcard/Games) when Home has not listed it yet. */
    private Game discoverByTitleId(String tid) {
        if (!Environment.isExternalStorageManager()) return null;
        java.util.LinkedHashSet<File> roots = new java.util.LinkedHashSet<>();
        for (String d : dev.peanuts.PeanutsPrefs.gameDirs(this)) roots.add(new File(d));
        File def = new File("/sdcard/Games");
        if (def.isDirectory()) roots.add(def);
        for (File root : roots) {
            File[] kids = root.listFiles();
            if (kids == null) continue;
            for (File sub : kids) {
                if (!sub.isDirectory() || sub.getName().startsWith(".")) continue;
                File packDir = findPackForTitle(sub, tid);
                if (packDir == null) continue;
                File game = findGameInFolder(sub, tid);
                if (game == null) continue;
                Game r = ready(game, tid, packDir);
                if (r != null) return r;
            }
        }
        return null;
    }

    private static File findPackForTitle(File dir, String tid) {
        File ap = new File(dir, "android-pack");
        if (isPackFor(ap, tid)) return ap;
        File[] workKids = new File(dir, tid + "-work").listFiles(File::isDirectory);
        if (workKids != null) for (File k : workKids) if (isPackFor(k, tid)) return k;
        return null;
    }

    private static boolean isPackFor(File dir, String tid) {
        if (!new File(dir, "pack.tsv").isFile()) return false;
        try { return Pack.read(dir).titleId.equalsIgnoreCase(tid); } catch (IOException e) { return false; }
    }

    private static File findGameInFolder(File dir, String tid) {
        File[] kids = dir.listFiles();
        if (kids != null) {
            for (File f : kids) {
                if (f.isFile() && Nup.isNup(f)) {
                    try {
                        String id = Pack.playableIdOf(f);
                        if (tid.equalsIgnoreCase(id)) return f;
                        for (String m : Pack.nupMembers(f)) if (tid.equalsIgnoreCase(m)) return f;
                    } catch (IOException ignored) {}
                }
            }
        }
        if (Pack.npdmOf(dir) != null) {
            try { if (tid.equalsIgnoreCase(Pack.playableIdOf(dir))) return dir; } catch (IOException ignored) {}
        }
        if (kids != null) {
            for (File f : kids) {
                if (!f.isDirectory() || f.getName().startsWith(".") || f.getName().equals("android-pack") || f.getName().endsWith("-work")) continue;
                if (Pack.npdmOf(f) != null) {
                    try { if (tid.equalsIgnoreCase(Pack.playableIdOf(f))) return f; } catch (IOException ignored) {}
                }
            }
        }
        return null;
    }

    /** A card on the list: played when it can start now, else Home shows it (its Play says what is missing: a lost .nup offers to pick it again) */
    private void byGame(Game g) {
        File game = new File(g.gameDir);
        new Thread(() -> {
            Game r = PickedNup.is(this, g.gameDir) && PickedNup.problem(this, game) != null ? null : ready(game, g.titleId);
            runOnUiThread(() -> { if (isFinishing()) return; if (r != null) play(r); else home(game); });
        }, "nx-frontend").start();
    }

    private void play(Game g) {
        // use Home's launch warning and per-game driver picker when a choice is needed.
        if (GpuDriver.launchesSystem(this, g.titleId)) { home(new File(g.gameDir)); return; }
        // a shortcut or a frontend plays the build with mods too, as Home's Play does (MainActivity.launch): it started the normal pack, so a game
        // with code mods on ran without them (GitHub issue #12: a Luminescent Platinum save read by the unmodded game). The same rule as there: the variant when
        // it is built and fits. When it is not (not made yet, or made by another version of the app), Home's Play takes over (home: its question says when the
        // build is ready, issue #514), never a start of the normal pack, which wrote over the modded game's save at its start
        String pack = g.packDir;
        boolean[] notBuilt = {false};
        String modPack = dev.peanuts.settings.ModsSection.packToPlay(this, g.titleId, g.gameDir, g.packDir, () -> notBuilt[0] = true);
        if (modPack != null && !modPack.equals(g.packDir)) {
            java.io.File mp = new java.io.File(modPack);
            boolean refuse;
            try { refuse = PackCheck.blocking(this, Pack.read(mp), new java.io.File(g.gameDir)) != null || !shadersPlayable(mp, g.titleId); } catch (java.io.IOException e) { refuse = true; }
            if (!refuse) pack = modPack;
            else notBuilt[0] = true;   // Home's Play asks, or says what is wrong with the pack
        }
        if (notBuilt[0]) { home(new java.io.File(g.gameDir)); return; }

        Intent play = new Intent(this, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                .putExtra("title_id", g.titleId).putExtra("name", g.name).putExtra("game", g.gameDir).putExtra("pack", pack).putExtra("frontend", true);   // pack, not g.packDir
        if (launchVariant != null && !launchVariant.isEmpty()) play.putExtra("variant", launchVariant);
        dev.peanuts.screens.Screens.startGame(this, play);   // Swap screens falls back to the current display if Android refuses the other one (#131)
        dev.peanuts.GameReturn.remember(this, g.titleId, g.name, g.gameDir, pack);   // the app's icon goes back to this game while it runs (GameReturn)
        finish();
    }

    /** Home, with the game when there is one (MainActivity.fromFrontend: its card's Play, or the steps a picked game takes) */
    private void home(File game) {
        Intent h = new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        if (game != null) h.putExtra("frontend_game", game.getPath());
        startActivity(h);
        finish();
    }

    /** Reads optional 3rd line variant (e.g. yomawari / shin) from a .nutshell entry file or SAF URI. */
    private String nutshellVariant(Intent i) {
        String text = null;
        String p = pathOf(i);
        if (p != null) {
            File f = new File(Frontend.normal(p));
            if (f.isFile() && f.length() <= 512) {
                try { text = new String(java.nio.file.Files.readAllBytes(f.toPath()), java.nio.charset.StandardCharsets.UTF_8); } catch (IOException ignored) {}
            }
        }
        if (text == null && i.getData() != null) {
            try (java.io.InputStream in = getContentResolver().openInputStream(i.getData())) {
                if (in != null) {
                    byte[] buf = new byte[512];
                    int n = 0;
                    for (int r; n < buf.length && (r = in.read(buf, n, buf.length - n)) > 0; ) n += r;
                    text = new String(buf, 0, n, java.nio.charset.StandardCharsets.UTF_8);
                }
            } catch (IOException | RuntimeException ignored) {}
        }
        if (text == null) return null;
        String[] lines = text.split("\\r?\\n");
        if (lines.length >= 3) {
            String v = lines[2].trim();
            if (!v.isEmpty() && v.matches("[A-Za-z0-9_-]+")) return v;
        }
        return null;
    }

    private void fail(String why) {
        new dev.peanuts.ui.Sheet(this, android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle("Cannot start the game").setMessage(why)
                .setPositiveButton("OK", null).setOnDismissListener(d -> finish()).show();
    }
}
