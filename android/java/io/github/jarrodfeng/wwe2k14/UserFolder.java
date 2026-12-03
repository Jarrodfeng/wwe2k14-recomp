// wwe2k14 Android port (S113 lane ANDSTORE; Jarrod 2026-12-02: "android 17 made the folder we use for storing data hard to access. I'd like
// to make it so Android users can choose a folder that holds their saves and mods ... Default would be a created WWE 2K14 folder in their
// downloads, or they can choose their own"). THE one place that decides where the player's own files live:
//   - never chosen ("unasked") or kept in the app ("app"): the app's own folder (Android/data/<package>/files), laid out as before:
//     the save in .local/share/wwe2k14 (the SDK's default user folder, HOME = that folder), photos in "WWE 2K14" (photo mode's default);
//   - a shared folder of ours, always named WWE 2K14 (Download/WWE 2K14 by default, or one made inside the folder the player picked: rootFor):
//     saves/, mods/, dlc/, game/, screenshots/, logos/ (S113 ANDLOGO) and the marker .wwe2k14-root.
// The app's working data (launcher settings, logs, reports, the shader and pipeline caches, tron previews, update downloads, markers)
// stays in the app's own folder either way. The native code opens files by path, so a shared folder needs "All files access"
// (MANAGE_EXTERNAL_STORAGE, Android 11+; WRITE_EXTERNAL_STORAGE on Android 9 / 10).
// Readers: LauncherActivity.jUserFolder (the phone launcher, mobile_main.cpp SaveDir / ModsDir / DlcDir / UsbGameDir) and
// GameActivity (addGameArgs: the game's --user_data_root, --cache_root and --wwe2k14_photo_dir).
// The choice: user_folder.txt in the app's own folder (one line: "app" or the shared folder's path). A move that has not finished:
// user_folder_move.txt (its target, the items it took on, then the originals to delete once the choice is written), finished by the next
// launcher start (LauncherActivity.onCreate) if the app was killed.
package io.github.jarrodfeng.wwe2k14;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class UserFolder {
    private static final String TAG = "wwe2k14";
    static final String APP = "app";
    private static final String CHOICE_FILE = "user_folder.txt", MOVE_FILE = "user_folder_move.txt", STAGING = ".moving";
    // (S113 review, main session decision 6) A shared files folder is always one of ours: named WWE 2K14, with this marker in it.
    private static final String ROOT_NAME = "WWE 2K14", MARKER = ".wwe2k14-root";
    // The journal's lines after its first (the target): an item this move took on, an original to delete once the choice is written.
    private static final String ITEM = "item ", DELETE = "delete ";
    // Each of the player's items: its name in the app's own folder, its name in a shared folder.
    private static final String[][] ITEMS = {
        {".local/share/wwe2k14", "saves"},
        {"mods", "mods"},
        {"dlc", "dlc"},
        {"game", "game"},
        {"WWE 2K14", "screenshots"},
        {"logos", "logos"},  // S113 ANDLOGO: 2K14_LOGO<N>.<ext>, each imported logo's picked file (phone launcher logos_group.inc)
    };
    private static final int SAVES = 0, PHOTOS = 4;
    // The shader / pipeline caches: the SDK keeps them in <save folder>/cache unless told; they stay in the app's own folder (addGameArgs
    // passes --cache_root there), so a move never carries them and the shader precompile's stamp stays true.
    private static final String CACHE = "cache";

    interface Progress { void at(long done, long total); }

    static final class Result {
        final boolean ok;
        final String message;
        Result(boolean ok, String message) { this.ok = ok; this.message = message; }
    }

    private UserFolder() {}

    static File appDir(Context c) {
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    /** The shared folder offered first: Download/WWE 2K14 on the phone's own storage. */
    static File defaultDir() {
        return new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), ROOT_NAME);
    }

    /**
     * (S113 review, main session decision 6) The files folder for a folder the player picked: never the picked folder itself (its own
     * game / mods / saves / dlc / screenshots folders, Pictures' or DCIM's Screenshots among them, would be merged into and carried away
     * by a later move back into the app) but a WWE 2K14 folder made inside it, as the Download default is; the picked folder itself only
     * when it already is a files folder of ours (it holds the marker).
     */
    static File rootFor(File picked) {
        if (picked == null) return null;
        return new File(picked, MARKER).isFile() ? picked : new File(picked, ROOT_NAME);
    }

    /** null = never chosen; "app"; or a shared folder's path. */
    static String choice(Context c) { return readLine(new File(appDir(c), CHOICE_FILE)); }

    /** The target of a move that has not finished ("app" = back into the app's folder), or null. */
    static String moving(Context c) { return readLine(new File(appDir(c), MOVE_FILE)); }

    /** May the app open files by path in shared storage? */
    static boolean allowed(Context c) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private static boolean isShared(String choice) { return choice != null && !choice.equals(APP); }

    /** The folder that holds mods/, dlc/ and game/. */
    static File root(Context c) {
        String ch = choice(c);
        return isShared(ch) ? new File(ch) : appDir(c);
    }

    private static File item(File root, boolean shared, int k) { return new File(root, ITEMS[k][shared ? 1 : 0]); }

    static File saves(Context c) { String ch = choice(c); return item(root(c), isShared(ch), SAVES); }
    static File photos(Context c) { String ch = choice(c); return item(root(c), isShared(ch), PHOTOS); }
    static File cache(Context c) { return new File(item(appDir(c), false, SAVES), CACHE); }

    /** "unasked", "app", "shared", "moving" (a move has not finished) or "lost" (the shared folder or All files access is gone). */
    static String state(Context c) {
        if (moving(c) != null) return "moving";
        String ch = choice(c);
        if (ch == null) return "unasked";
        if (!isShared(ch)) return APP;
        File r = new File(ch);
        return allowed(c) && r.isDirectory() && r.canWrite() ? "shared" : "lost";
    }

    /**
     * Every game run (GameActivity): the game's save folder, its caches (where they always were) and photo mode's folder. A run that
     * names its own save (the launcher's diagnostics: a save of their own) keeps the SDK's defaults beside it, as before.
     */
    static void addGameArgs(Context c, List<String> list) {
        if (has(list, "--user_data_root=")) return;
        list.add("--user_data_root=" + saves(c).getAbsolutePath());
        if (!has(list, "--cache_root=")) list.add("--cache_root=" + cache(c).getAbsolutePath());
        if (!has(list, "--wwe2k14_photo_dir=")) list.add("--wwe2k14_photo_dir=" + photos(c).getAbsolutePath());
    }

    private static boolean has(List<String> list, String prefix) {
        for (String a : list) if (a.startsWith(prefix)) return true;
        return false;
    }

    /**
     * The system folder picker's answer (ACTION_OPEN_DOCUMENT_TREE) as a path: the phone's own storage ("primary:Download/WWE 2K14") or an
     * SD card ("1234-ABCD:Games"). null = a place with no path (a cloud or app provider). The files folder in it is rootFor's.
     */
    static File fromTree(Context c, Uri tree) {
        if (tree == null || !"com.android.externalstorage.documents".equals(tree.getAuthority())) return null;
        String id;
        try {
            id = DocumentsContract.getTreeDocumentId(tree);
        } catch (Exception e) {
            return null;
        }
        int colon = id == null ? -1 : id.indexOf(':');
        if (colon < 0) return null;
        String vol = id.substring(0, colon), rel = id.substring(colon + 1);
        File base = null;
        if (vol.equals("primary")) base = Environment.getExternalStorageDirectory();
        else if (vol.equals("home")) base = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS);
        else {
            if (Build.VERSION.SDK_INT >= 30) {
                StorageManager sm = c.getSystemService(StorageManager.class);
                if (sm != null)
                    for (StorageVolume v : sm.getStorageVolumes())
                        if (vol.equalsIgnoreCase(v.getUuid()) && v.getDirectory() != null) base = v.getDirectory();
            }
            if (base == null) base = new File("/storage/" + vol);
        }
        return rel.isEmpty() ? base : new File(base, rel);
    }

    /**
     * Moves the player's items to `target` (null = back into the app's own folder) and makes it the choice. Never a merge (S113 review,
     * main session decision 7): an item with content in both places stops the move before anything changes, naming every such item; an
     * item ours lacks is used as the target has it; an item only ours has moves. Renames where the storage allows, else copies (free space
     * checked first). The journal holds the target, the items taken on, and (written just before the choice) the originals to delete; the
     * choice written is the move's one commit point: before it every way out puts back what was moved, after it the originals are deleted,
     * by this run or by the next start (decision 8). resume = finishing a move an app kill interrupted (LauncherActivity.onCreate).
     */
    static synchronized Result move(Context c, File target, boolean resume, Progress progress) {
        File app = appDir(c);
        File journal = new File(app, MOVE_FILE);
        String to = target == null ? APP : target.getAbsolutePath();
        List<String> lines = readLines(journal);
        if (resume) {
            // (review) A resume finishes a move whose journal is still there. Two resumes can be queued on this lock (an activity rebuilt
            // in the same process while a move runs): the second finds the journal gone and must not run that move again.
            if (lines.isEmpty()) return new Result(false, "");
            // (decision 8) The choice is already the target: the move happened; what is left is deleting the originals it lists.
            if (lines.get(0).equals(choice(c))) return cleanUp(journal, lines);
        } else if (!writeLines(journal, Collections.singletonList(to))) {
            return new Result(false, "The app's own folder is not writable: nothing was moved.");
        }
        Result r;
        try {
            r = moveImpl(c, app, journal, target, resume ? lines : null, progress);
        } catch (Throwable t) {  // (never an uncaught exception on the move thread)
            Log.w(TAG, "user folder: move failed", t);
            r = new Result(false, "The move stopped (" + t + "). Nothing was changed.");
        }
        if (!r.ok) journal.delete();
        return r;
    }

    // The journal's last stage at a start: the choice is written, the originals it lists are deleted now.
    private static Result cleanUp(File journal, List<String> lines) {
        int n = 0;
        for (String l : lines)
            if (l.startsWith(DELETE)) {
                deleteTree(new File(l.substring(DELETE.length())));
                n++;
            }
        journal.delete();
        Log.i(TAG, "user folder: the move's clean-up finished at this start (" + n + " original(s) deleted)");
        return new Result(true, n > 0 ? "Finished cleaning up the old folder after the move of your files (" + n + " left-over item(s) removed)."
                                      : "");
    }

    private static Result moveImpl(Context c, File app, File journal, File target, List<String> resumed, Progress progress)
            throws IOException {
        String from = choice(c), to = target == null ? APP : target.getAbsolutePath();
        boolean fromShared = isShared(from), toShared = target != null;
        File fromRoot = fromShared ? new File(from) : app, toRoot = toShared ? target : app;
        if (toShared) {
            if (!allowed(c)) return new Result(false, "All files access is off: your files stay where they are.");
            if (!toRoot.isDirectory() && !toRoot.mkdirs()) return new Result(false, "Could not make the folder " + toRoot + ".");
            File probe = new File(toRoot, ".wwe2k14_probe");
            try (OutputStream o = new FileOutputStream(probe)) {
                o.write('1');
            } catch (IOException e) {
                return new Result(false, "The app cannot write in " + toRoot + " (" + e.getMessage() + "). Choose another folder.");
            }
            probe.delete();
        }
        String a = fromRoot.getCanonicalPath(), b = toRoot.getCanonicalPath();
        if (fromShared == toShared && a.equals(b)) {
            commit(app, target);
            journal.delete();
            return new Result(true, toShared ? "Your files are in " + toRoot + "." : "Your files stay in the app's own folder.");
        }
        if (toShared && (b.startsWith(a + File.separator) || (fromShared && a.startsWith(b + File.separator))))
            return new Result(false, "Choose a folder outside the one your files are in now: nothing was changed.");
        boolean unreachable = fromShared && !fromRoot.isDirectory();

        // The items this move took on before an app kill (the journal's "item" lines): their content in the target is ours, arrived.
        Set<Integer> ours = new HashSet<>();
        if (resumed != null)
            for (String l : resumed)
                if (l.startsWith(ITEM)) ours.add(Integer.parseInt(l.substring(ITEM.length()).trim()));

        List<File[]> ops = new ArrayList<>();
        List<File> arrived = new ArrayList<>();  // (resume) a copy that had arrived whole: its original is deleted after the choice
        List<String> both = new ArrayList<>(), used = new ArrayList<>();
        List<Integer> items = new ArrayList<>();
        for (int k = 0; k < ITEMS.length; k++) {
            File src = item(fromRoot, fromShared, k), dst = item(toRoot, toShared, k);
            boolean keepCache = k == SAVES && !fromShared;  // the caches stay in the app's own folder
            boolean srcHas = present(src, keepCache), dstHas = present(dst, k == SAVES && !toShared);
            if (!srcHas) {  // nothing of ours: the target's, if any, is used as it is (or, resuming, is ours that arrived)
                if (dstHas && !ours.contains(k)) used.add(ITEMS[k][1]);
                continue;
            }
            boolean resuming = ours.contains(k);
            if (dstHas && !resuming) {
                both.add(ITEMS[k][1]);
                continue;
            }
            items.add(k);
            if (!dst.exists() && !keepCache) {
                ops.add(new File[] {src, dst});
                continue;
            }
            File[] kids = src.isDirectory() ? src.listFiles() : null;
            if (kids == null) {
                both.add(ITEMS[k][1]);
                continue;
            }
            for (File kid : kids) {
                String name = kid.getName();
                if ((keepCache && name.equals(CACHE)) || name.endsWith(STAGING)) continue;
                File d = new File(dst, name);
                if (!d.exists()) ops.add(new File[] {kid, d});
                else if (resuming) arrived.add(kid);
                else if (!both.contains(ITEMS[k][1])) both.add(ITEMS[k][1]);
            }
        }
        if (!both.isEmpty())
            return new Result(false, "Both places hold " + String.join(", ", both) + " (" + fromRoot + " and " + toRoot + "): move or rename "
                    + (both.size() == 1 ? "one of them" : "one of each") + " first, or choose another folder. Nothing was changed.");
        List<String> plan = new ArrayList<>();
        plan.add(to);
        for (int k : items) plan.add(ITEM + k);
        if (!writeLines(journal, plan)) return new Result(false, "The app's own folder is not writable: nothing was moved.");

        // Renames first (the same storage: instant); what cannot be renamed is copied. Until the choice is written every way out (a
        // failure, an exception, the choice itself not written) puts back the renames and deletes the copies (the finally below): the
        // old place stays whole and stays the choice.
        List<File[]> renamed = new ArrayList<>(), copy = new ArrayList<>();
        List<File> copied = new ArrayList<>();
        File part = null;  // the copy being made
        long need = 0;
        boolean committed = false;
        try {
            for (File[] op : ops) {
                File parent = op[1].getParentFile();
                if (parent != null && !parent.isDirectory()) parent.mkdirs();
                deleteTree(staging(op[1]));  // a copy an interrupted move left
                if (op[0].renameTo(op[1])) renamed.add(op);
                else copy.add(op);
            }
            for (File[] op : copy) need += sizeOf(op[0]);
            long free = toRoot.getUsableSpace();
            if (need > 0 && free < need + (64L << 20))
                return new Result(false, "Not enough free storage to move your files: they need " + (need >> 20) + " MB and " + toRoot
                        + " has " + (free >> 20) + " MB free. Nothing was changed.");
            long[] done = {0};
            byte[] buf = new byte[1 << 20];
            for (File[] op : copy) {
                part = staging(op[1]);
                copyTree(op[0], part, buf, done, need, progress);
                if (!part.renameTo(op[1])) throw new IOException("could not finish " + op[1]);
                part = null;
                copied.add(op[1]);
            }
            // (decision 8) the originals to delete go into the journal before the choice: a kill after the choice leaves them to the next start
            List<String> last = new ArrayList<>(plan);
            for (File[] op : copy) last.add(DELETE + op[0].getAbsolutePath());
            for (File f : arrived) last.add(DELETE + f.getAbsolutePath());
            if (!writeLines(journal, last)) throw new IOException("could not write the journal in " + app);
            commit(app, target);
            committed = true;
        } catch (IOException e) {
            Log.w(TAG, "user folder: move failed", e);
            return new Result(false, "Your files could not be moved (" + e.getMessage() + "). Nothing was changed.");
        } finally {
            if (!committed) {
                if (part != null) deleteTree(part);
                for (File f : copied) deleteTree(f);
                undo(renamed);
            }
        }
        for (File[] op : copy) deleteTree(op[0]);  // the originals of the copies (the new place is already the choice)
        for (File f : arrived) deleteTree(f);
        for (int k = 0; k < ITEMS.length; k++) {
            File src = item(fromRoot, fromShared, k);
            if (!(k == SAVES && !fromShared)) deleteEmptyDirs(src);  // (the app's save folder keeps its cache)
        }
        journal.delete();
        Log.i(TAG, "user folder: now " + (toShared ? toRoot : "the app's own folder") + ": " + ops.size() + " moved (" + copy.size()
                + " copied, " + (need >> 20) + " MB), " + arrived.size() + " arrived before, " + used.size() + " used as found");
        StringBuilder msg = new StringBuilder(toShared ? "Your files are now in " + toRoot + "." : "Your files are back in the app's own folder.");
        if (unreachable) msg.append(" Nothing came from ").append(fromRoot).append(": it could not be reached, so whatever is there stays there.");
        if (!used.isEmpty()) msg.append(" Already there and used as they are: ").append(String.join(", ", used)).append(".");
        return new Result(true, msg.toString());
    }

    // The choice written (the move's commit point); a shared folder gets the marker that makes it a files folder of ours first.
    private static void commit(File app, File target) throws IOException {
        if (target != null)
            try (OutputStream o = new FileOutputStream(new File(target, MARKER))) {
                o.write("WWE 2K14 files folder (the app's saves, mods, DLC, game folder, screenshots)\n".getBytes(StandardCharsets.UTF_8));
            }
        if (!writeLine(new File(app, CHOICE_FILE), target == null ? APP : target.getAbsolutePath()))
            throw new IOException("could not write the choice in " + app);
    }

    // An item with something in it (a cache of the app's save and a stopped copy do not count).
    private static boolean present(File f, boolean ignoreCache) {
        if (f.isFile()) return true;
        File[] kids = f.listFiles();
        if (kids == null) return false;
        for (File k : kids) if (!(ignoreCache && k.getName().equals(CACHE)) && !k.getName().endsWith(STAGING)) return true;
        return false;
    }

    private static File staging(File dst) { return new File(dst.getParentFile(), dst.getName() + STAGING); }

    private static void undo(List<File[]> renamed) {
        for (int i = renamed.size() - 1; i >= 0; --i) {
            File[] op = renamed.get(i);
            if (!op[1].renameTo(op[0])) Log.w(TAG, "user folder: could not put back " + op[1] + " -> " + op[0]);
        }
    }

    private static long sizeOf(File f) {
        if (!f.isDirectory()) return f.length();
        long n = 0;
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) n += sizeOf(k);
        return n;
    }

    private static void copyTree(File src, File dst, byte[] buf, long[] done, long total, Progress progress) throws IOException {
        if (src.isDirectory()) {
            if (!dst.isDirectory() && !dst.mkdirs()) throw new IOException("cannot make " + dst);
            File[] kids = src.listFiles();
            if (kids == null) throw new IOException("cannot list " + src);
            for (File k : kids) copyTree(k, new File(dst, k.getName()), buf, done, total, progress);
            return;
        }
        try (InputStream in = new FileInputStream(src); OutputStream out = new FileOutputStream(dst)) {
            for (int n; (n = in.read(buf)) > 0; ) {
                out.write(buf, 0, n);
                done[0] += n;
                if (progress != null) progress.at(done[0], total);
            }
        }
        dst.setLastModified(src.lastModified());
    }

    private static void deleteTree(File f) {
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) for (File k : kids) deleteTree(k);
        }
        f.delete();
    }

    private static void deleteEmptyDirs(File f) {
        if (!f.isDirectory()) return;
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteEmptyDirs(k);
        kids = f.listFiles();
        if (kids != null && kids.length == 0) f.delete();
    }

    private static String readLine(File f) {
        List<String> l = readLines(f);
        return l.isEmpty() ? null : l.get(0);
    }

    // The file's non-empty lines, trimmed (none when it is missing or unreadable).
    private static List<String> readLines(File f) {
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

    private static boolean writeLine(File f, String line) { return writeLines(f, Collections.singletonList(line)); }

    // Whole lines or nothing: written beside, then renamed over the old file (Files.move: rename(2) on the phone; also replaces on the PC,
    // where File.renameTo does not, for tools/android/user_folder.ps1).
    private static boolean writeLines(File f, List<String> lines) {
        File tmp = new File(f.getPath() + ".tmp");
        try {
            try (OutputStream o = new FileOutputStream(tmp)) {
                for (String line : lines) o.write((line + "\n").getBytes(StandardCharsets.UTF_8));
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
