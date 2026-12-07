// wwe2k14 Android port: THE one place that decides where the player's own files live. S112 APPFOLDER (docs/research/s112/APPFOLDER.md;
// Jarrod 2026-12-05 chose design B: no All files access, the permission six virus scanners flagged): always the app's own folder
// (Android/data/<package>/files), laid out as it always was there:
//   saves = .local/share/wwe2k14 (the SDK's default user folder, HOME = that folder), mods/, dlc/, game/, photos = "WWE 2K14" (photo mode's
//   default), logos/ (S113 ANDLOGO: 2K14_LOGO<N>.<ext>, each imported logo's picked file).
// Every reader (the game, the phone launcher, the Arena Viewer, the Java copiers) opens them by path and needs no permission. Players reach
// them through FilesProvider: the Files app's "WWE 2K14" entry (and every system file picker) shows the six folders under the names a 0.5.x
// shared folder gave them (saves, mods, dlc, game, screenshots, logos).
// The app's working data (launcher settings, logs, reports, the shader and pipeline caches, tron previews, update downloads, markers) is in
// the same folder and is not shown there.
// 0.5.0 - 0.5.2 (S113 ANDSTORE) could keep the files in a shared folder (Download/WWE 2K14 or one inside a picked folder) through All files
// access. Its choice is user_folder.txt (one line: "app" or that folder's path). A path there is now only where FolderMigration copies from:
// state "migrate" until the copy is done or the player skips it, then the choice is "app". 0.5.x's move journal (user_folder_move.txt) is
// no longer read: whatever it lists stays where it is.
// Readers: LauncherActivity.jUserFolder (the phone launcher, mobile_main.cpp SaveDir / ModsDir / DlcDir / UsbGameDir), GameActivity
// (addGameArgs: the game's --user_data_root, --cache_root and --wwe2k14_photo_dir), FilesProvider (fileFor), FolderMigration (item).
package io.github.jarrodfeng.wwe2k14;

import android.content.Context;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

final class UserFolder {
    private static final String TAG = "wwe2k14";
    static final String APP = "app";
    private static final String CHOICE_FILE = "user_folder.txt";
    /** 0.5.x's marker in a shared files folder of ours (UserFolder.commit wrote it there): how a picked folder is known as one. */
    static final String MARKER = ".wwe2k14-root";
    /** Each of the player's folders: its name in the app's own folder, its name in the Files app (= its name in a 0.5.x shared folder). */
    static final String[][] ITEMS = {
        {".local/share/wwe2k14", "saves"},
        {"mods", "mods"},
        {"dlc", "dlc"},
        {"game", "game"},
        {"WWE 2K14", "screenshots"},
        {"logos", "logos"},
    };
    static final int SAVES = 0, GAME = 3, PHOTOS = 4;
    /** What FolderMigration found already in the app at a name it copied in: moved here, never deleted (shown in the Files app too). */
    static final String[] KEPT = {"kept_before_0.5.3", "kept before 0.5.3"};
    /** The id of the Files app's top folder ("WWE 2K14"); every other document id is "<shown name>[/<path inside it>]". */
    static final String DOC_TOP = "top";
    // The shader / pipeline caches: the SDK keeps them in <save folder>/cache (addGameArgs passes --cache_root there). The app's own: never
    // shown in the Files app, never copied by FolderMigration.
    static final String CACHE = "cache";

    private UserFolder() {}

    static File appDir(Context c) {
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    static File item(File app, int k) { return new File(app, ITEMS[k][0]); }

    /** null = never chosen; "app"; or a 0.5.x shared folder's path (not copied in yet). */
    static String choice(Context c) { return readLine(new File(appDir(c), CHOICE_FILE)); }

    /** The 0.5.x shared folder FolderMigration has not copied in yet (its path), or null. */
    static String oldShared(Context c) {
        String ch = choice(c);
        return ch != null && !ch.equals(APP) ? ch : null;
    }

    /** "app", or "migrate": a 0.5.x shared folder is waiting to be copied in (the launcher's first screen; PLAY waits). */
    static String state(Context c) { return oldShared(c) != null ? "migrate" : APP; }

    /** The folder that holds mods/, dlc/ and game/. */
    static File root(Context c) { return appDir(c); }

    static File saves(Context c) { return item(appDir(c), SAVES); }
    static File photos(Context c) { return item(appDir(c), PHOTOS); }
    static File cache(Context c) { return new File(saves(c), CACHE); }

    /** FolderMigration's commit point: the app's own folder is the choice (a 0.5.x path is never read again). */
    static boolean setChoiceApp(File app) { return writeLines(new File(app, CHOICE_FILE), Collections.singletonList(APP)); }

    // S112 FOLDERPOP review (the coordinator's call: a mistaken START FRESH must never cost the old files): START FRESH leaves the 0.5.x
    // folder's path on record here (FolderMigration.skip), so SAVES keeps COPY MY OLD FILES (LauncherActivity jChangeUserFolder "later")
    // until a copy of it commits (FolderMigration: clearDeclined). The state stays "app": the launcher's card does not come back.
    private static final String DECLINED_FILE = "old_folder_declined.txt";

    /** The 0.5.x folder START FRESH left behind (its path), or null. */
    static String declined(Context c) { return readLine(new File(appDir(c), DECLINED_FILE)); }

    /** The choice as the file holds it (null = never chosen), for FolderMigration (which has the folder, not a Context). */
    static String choiceIn(File app) { return readLine(new File(app, CHOICE_FILE)); }

    static boolean setDeclined(File app, String path) { return writeLines(new File(app, DECLINED_FILE), Collections.singletonList(path)); }

    static void clearDeclined(File app) { new File(app, DECLINED_FILE).delete(); }

    /**
     * Every game run (GameActivity): the game's save folder, its caches (where they always were) and photo mode's folder. A run that
     * names its own save (the launcher's diagnostics: a save of their own) keeps the SDK's defaults beside it, as before. S115 SLOTPHONE: the
     * launcher's runs on a save slot name the slot (--user_data_root=<saves>/slots/NN) AND the machine's folder (--wwe2k14_shared_root=
     * <saves>): they still get the caches and the photos here, machine-wide (an explicit --cache_root is never moved by the game: S115
     * GAMEROOT src/shared_root.h MoveCache), so the ten slots share one cache.
     */
    static void addGameArgs(Context c, List<String> list) {
        final boolean slot = has(list, "--wwe2k14_shared_root=");
        if (has(list, "--user_data_root=") && !slot) return;
        if (!slot) list.add("--user_data_root=" + saves(c).getAbsolutePath());
        if (!has(list, "--cache_root=")) list.add("--cache_root=" + cache(c).getAbsolutePath());
        if (!has(list, "--wwe2k14_photo_dir=")) list.add("--wwe2k14_photo_dir=" + photos(c).getAbsolutePath());
    }

    private static boolean has(List<String> list, String prefix) {
        for (String a : list) if (a.startsWith(prefix)) return true;
        return false;
    }

    // ------------------------------------------------------------------ FilesProvider's document ids (pure: host-tested)

    /** The folder in the app a top-level name of the Files app stands for (one of ITEMS' shown names, or KEPT's); null = none. */
    static File shownDir(File app, String shown) {
        for (int k = 0; k < ITEMS.length; k++)
            if (ITEMS[k][1].equals(shown)) return item(app, k);
        return KEPT[1].equals(shown) ? new File(app, KEPT[0]) : null;
    }

    /** A path inside a shown folder that the Files app never shows: the save folder's shader / pipeline cache (the app's own). */
    static boolean hidden(String shown, String rel) {
        return shown.equals(ITEMS[SAVES][1]) && (rel.equals(CACHE) || rel.startsWith(CACHE + "/"));
    }

    /**
     * The file a document id names ("saves/content/x.dat" -> <app>/.local/share/wwe2k14/content/x.dat). null = refused: DOC_TOP (no file),
     * a first name that is not a shown folder, a ".." / backslash / NUL (DocIds.normalize: nothing outside the folder is ever named), the
     * save folder's cache, and (review) an id not in its one form (an empty or "." segment, a trailing slash): FilesProvider hands out no
     * other, and "saves/" would name the save folder itself, which deleteDocument / renameDocument allow only below the six.
     */
    static File fileFor(File app, String docId) {
        if (docId == null) return null;
        int slash = docId.indexOf('/');
        String shown = slash < 0 ? docId : docId.substring(0, slash);
        String raw = slash < 0 ? "" : docId.substring(slash + 1);
        String rel = DocIds.normalize(raw);
        File base = shownDir(app, shown);
        if (base == null || rel == null || !rel.equals(raw) || (slash >= 0 && rel.isEmpty()) || hidden(shown, rel)) return null;
        return rel.isEmpty() ? base : new File(base, rel);
    }

    // ------------------------------------------------------------------ small files

    private static String readLine(File f) {
        List<String> l = readLines(f);
        return l.isEmpty() ? null : l.get(0);
    }

    /** The file's non-empty lines, trimmed (none when it is missing or unreadable). */
    static List<String> readLines(File f) {
        List<String> out = new ArrayList<>();
        if (!f.isFile()) return out;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(f), StandardCharsets.UTF_8))) {
            for (String s; (s = r.readLine()) != null; )
                if (!s.trim().isEmpty()) out.add(s.trim());
        } catch (IOException e) {
            Log.w(TAG, "user folder: cannot read " + f, e);
            out.clear();
        }
        return out;
    }

    // Whole lines or nothing: written beside, then renamed over the old file (Files.move: rename(2) on the phone; also replaces on the PC,
    // where File.renameTo does not, for tools/android/user_folder.ps1).
    static boolean writeLines(File f, List<String> lines) {
        File tmp = new File(f.getPath() + ".tmp");
        try {
            try (FileOutputStream o = new FileOutputStream(tmp)) {
                for (String line : lines) o.write((line + "\n").getBytes(StandardCharsets.UTF_8));
                o.getFD().sync();  // (review) on the storage before the rename makes it the file (the journal's "copied" comes before the install)
            }
            Files.move(tmp.toPath(), f.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
            return true;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "user folder: cannot write " + f, e);
            if (tmp.isFile()) tmp.delete();
            return false;
        }
    }
}
