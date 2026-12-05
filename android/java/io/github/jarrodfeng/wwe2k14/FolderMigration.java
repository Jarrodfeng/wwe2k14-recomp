// wwe2k14 Android port (S112 APPFOLDER, docs/research/s112/APPFOLDER.md; Jarrod: "prompt people right away ... first launch on 0.5.3").
// The one-time copy of a 0.5.x shared files folder (Download/WWE 2K14, or the WWE 2K14 folder inside one the player picked; its six folders
// saves / mods / dlc / game / screenshots / logos) into the app's own folder (UserFolder.java's layout). It reads the old folder through a
// Source: on the phone the grant Android's folder picker gives (LauncherActivity.treeSource over DocTree), never by path (no All files
// access). Pure java.io: host-tested by tools/android/user_folder.ps1 (UserFolderTest).
//   1. copy: every file of the six folders into <app>/.migrating/<shown name>/..., each written beside as <name>.wwe2k14copy, synced to
//      the storage and renamed once its byte count equals the size the folder's listing gave; a file already staged at its size (a copy an
//      app kill stopped) is kept, not read again. Free space is checked first. Not copied (review): a disc image at the top of game/ (the
//      game as 0.5.x's launcher read it): it stays in the old folder and the launcher reads it from there through the picker's grant
//      (leaveImages, Result.gameRel).
//   2. verify: every planned file is staged at its listed size (a size check: the content is what was read, never compared again); the
//      journal then says "copied".
//   3. install: each staged entry is renamed into its folder in the app (the same storage: a rename); an entry the app already has at
//      that name is moved into <app>/kept_before_0.5.3/<shown name>/ first (never deleted).
//   4. commit: the choice becomes "app" (UserFolder.setChoiceApp); the staging folder and the journal go.
// The old folder is only read: nothing in it is changed or deleted. A run stopped anywhere (an app kill, a failure) leaves the choice as it
// was (state "migrate": the launcher shows the screen again) and the next run continues from the journal; once the journal says "copied"
// the rest needs nothing from the old folder, and START FRESH finishes it too (skip: never half the old files in place).
package io.github.jarrodfeng.wwe2k14;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;

final class FolderMigration {
    /** The journal in the app's folder: line 1 the old folder's grant (a tree address), line 2 its files folder's id, then "copied". */
    static final String JOURNAL = "old_folder_copy.txt";
    static final String STAGE = ".migrating", PART = ".wwe2k14copy", COPIED = "copied";
    // (review) the journal's line for each disc image the copy left in the old folder (leaveImages); the first is Result.gameRel.
    private static final String GAME = "game ";
    // 0.5.x's own copies of an unfinished move (UserFolder.move's staging names): never the player's files, never copied.
    private static final String OLD_STAGING = ".moving";

    static final class Entry {
        final String name;
        final boolean dir;
        final long size, mtime;
        Entry(String name, boolean dir, long size, long mtime) {
            this.name = name;
            this.dir = dir;
            this.size = size;
            this.mtime = mtime;
        }
    }

    /** The old folder as FolderMigration reads it; paths are '/'-separated inside its files folder ("" = the folder itself). */
    interface Source {
        /** The children of rel; null = not a folder or not reachable. */
        List<Entry> list(String rel) throws IOException;
        InputStream open(String rel) throws IOException;
    }

    interface Progress { void at(long done, long total); }

    static final class Result {
        final boolean ok;
        final String message;
        /** (review) A done copy's disc image left in the old folder (its path inside it, "game/x.iso"), or null. */
        final String gameRel;
        Result(boolean ok, String message) { this(ok, message, null); }
        Result(boolean ok, String message, String gameRel) { this.ok = ok; this.message = message; this.gameRel = gameRel; }
    }

    private static final class Plan {
        final String rel;
        final long size, mtime;
        Plan(String rel, long size, long mtime) { this.rel = rel; this.size = size; this.mtime = mtime; }
    }

    private FolderMigration() {}

    /** DocTree.list's row ("d" or "f", tab, size, tab, last modified ms, tab, name) as an Entry; null = not such a row. */
    static Entry parseRow(String row) {
        if (row == null) return null;
        String[] p = row.split("\t", 4);
        if (p.length != 4 || !(p[0].equals("d") || p[0].equals("f")) || p[3].isEmpty()) return null;
        try {
            return new Entry(p[3], p[0].equals("d"), Long.parseLong(p[1]), Long.parseLong(p[2]));
        } catch (NumberFormatException e) {
            return null;
        }
    }

    /** The journal's lines (empty = no copy started). */
    static List<String> journal(File app) { return UserFolder.readLines(new File(app, JOURNAL)); }

    /**
     * A copy from this source starts or continues: the same tree and folder as the journal = continue (what is staged stays); another =
     * whatever was staged from the old one is dropped first. false = the journal cannot be written.
     */
    static boolean begin(File app, String tree, String rootId) {
        List<String> j = journal(app);
        if (j.size() >= 2 && j.get(0).equals(tree) && j.get(1).equals(rootId)) return true;
        deleteTree(new File(app, STAGE));
        return UserFolder.writeLines(new File(app, JOURNAL), Arrays.asList(tree, rootId));
    }

    /** Copies (or finishes copying) the folder begin named; see the file's head. Never throws. */
    static Result run(File app, Source src, Progress progress) {
        try {
            return runImpl(app, src, progress);
        } catch (IOException | RuntimeException e) {
            return new Result(false, "The copy stopped (" + e.getMessage() + "). Nothing was changed: your files are still in the old "
                    + "folder; try again to continue where it stopped.");
        }
    }

    /** START FRESH: the app's own folder becomes the choice; the old folder is left as it is; a stopped copy's staging goes. */
    static Result skip(File app) {
        // (review) A copy already checked whole and partly put in place (journal "copied": a kill during the install) is finished, never
        // left half in place: it needs nothing from the old folder.
        if (journal(app).contains(COPIED)) {
            Result r = run(app, null, null);
            return r.ok ? new Result(true, "Your old files had already been copied and checked, so they were put in place. " + r.message, r.gameRel) : r;
        }
        // (S112 FOLDERPOP review) the old folder stays on record, written before the choice changes: SAVES keeps COPY MY OLD FILES.
        String old = UserFolder.choiceIn(app);
        if (old != null && !old.equals(UserFolder.APP) && !UserFolder.setDeclined(app, old))
            return new Result(false, "The app's own folder is not writable: nothing was changed.");
        if (!UserFolder.setChoiceApp(app)) return new Result(false, "The app's own folder is not writable: nothing was changed.");
        tidy(app);
        return new Result(true, "Started without your old files. They are still in the old folder: nothing there was changed. You can still "
                + "copy them in later: SAVES, COPY MY OLD FILES.");
    }

    /** After the commit (or a skip): the staging folder and the journal go (a kill between the commit and this leaves them: next start). */
    static void tidy(File app) {
        deleteTree(new File(app, STAGE));
        new File(app, JOURNAL).delete();
    }

    private static Result runImpl(File app, Source src, Progress progress) throws IOException {
        File journalFile = new File(app, JOURNAL), stage = new File(app, STAGE);
        List<String> j = journal(app);
        if (j.size() < 2) return new Result(false, "No copy was started: choose the old folder again.");
        long files = 0, bytes = 0;
        List<String> images = new ArrayList<>();
        if (!j.contains(COPIED)) {
            List<Entry> top = src.list("");
            if (top == null) return new Result(false, "The old folder cannot be read now: choose it again.");
            List<Plan> plan = new ArrayList<>();
            List<String> dirs = new ArrayList<>();
            int found = 0;
            for (String[] it : UserFolder.ITEMS) {
                Entry e = find(top, it[1]);
                if (e == null || !e.dir) continue;
                found++;
                dirs.add(it[1]);
                walk(src, it[1], it[1].equals(UserFolder.ITEMS[UserFolder.SAVES][1]), plan, dirs);
            }
            if (found == 0)
                return new Result(false, "That folder holds none of the WWE 2K14 folders (saves, mods, dlc, game, screenshots, logos): choose "
                        + "your WWE 2K14 folder. Nothing was changed.");
            images = leaveImages(plan);
            long need = 0;
            for (Plan p : plan) {
                bytes += p.size;
                if (!whole(stage, p)) need += p.size;
            }
            files = plan.size();
            long free = app.getUsableSpace();
            if (need > 0 && free < need + (64L << 20))
                return new Result(false, "Not enough free storage to copy your files: they need " + (need >> 20) + " MB and the phone has "
                        + (free >> 20) + " MB free. Free some space and try again. Nothing was changed.");
            for (String d : dirs) mkdirs(new File(stage, d));
            long[] done = {0};
            byte[] buf = new byte[1 << 20];
            for (Plan p : plan) {
                File dst = new File(stage, p.rel);
                if (whole(stage, p)) {
                    done[0] += p.size;
                    if (progress != null) progress.at(done[0], bytes);
                    continue;
                }
                File part = new File(dst.getPath() + PART);
                long n = 0;
                try (InputStream in = src.open(p.rel); FileOutputStream out = new FileOutputStream(part)) {
                    if (in == null) throw new IOException("cannot open " + p.rel);
                    for (int r; (r = in.read(buf)) > 0; ) {
                        out.write(buf, 0, r);
                        n += r;
                        done[0] += r;
                        if (progress != null) progress.at(done[0], bytes);
                    }
                    out.getFD().sync();  // (review) on the storage before its name says whole: a staged file at its size stays one after a power cut
                } catch (IOException | RuntimeException e) {
                    part.delete();  // (review) a full disk or a lost grant leaves no part taking the space the next try needs
                    throw e;
                }
                if (n != p.size) {
                    part.delete();
                    throw new IOException(p.rel + ": " + n + " bytes read, the folder lists " + p.size);
                }
                if (dst.exists()) deleteTree(dst);  // (a stale one of another size)
                if (!part.renameTo(dst)) throw new IOException("could not finish " + p.rel);
                if (p.mtime > 0) dst.setLastModified(p.mtime);
            }
            for (Plan p : plan)
                if (!whole(stage, p)) throw new IOException(p.rel + " is not whole after the copy");
            deleteParts(stage);  // (a part an app kill left beside a file that has since gone from the old folder: never installed)
            List<String> next = new ArrayList<>(j.subList(0, 2));
            next.add(COPIED);
            next.add("files " + files);
            next.add("bytes " + bytes);
            for (String g : images) next.add(GAME + g);
            if (!UserFolder.writeLines(journalFile, next)) throw new IOException("cannot write " + journalFile);
        } else {
            for (String l : j) {
                if (l.startsWith("files ")) files = parseLong(l.substring(6));
                if (l.startsWith("bytes ")) bytes = parseLong(l.substring(6));
                if (l.startsWith(GAME)) images.add(l.substring(GAME.length()));
            }
        }
        int kept = 0;
        for (int k = 0; k < UserFolder.ITEMS.length; k++) {
            File s = new File(stage, UserFolder.ITEMS[k][1]);
            File[] kids = s.listFiles();
            if (kids == null) continue;
            File d = UserFolder.item(app, k);
            mkdirs(d);
            for (File kid : kids) {
                File t = new File(d, kid.getName());
                if (t.exists()) {
                    keepAside(app, k, t);
                    kept++;
                }
                if (!kid.renameTo(t)) throw new IOException("could not put " + UserFolder.ITEMS[k][1] + "/" + kid.getName() + " in place");
            }
        }
        if (!UserFolder.setChoiceApp(app)) throw new IOException("could not write the choice in " + app);
        UserFolder.clearDeclined(app);  // (S112 FOLDERPOP review: a later copy after START FRESH is done: no COPY MY OLD FILES any more)
        tidy(app);
        String gameRel = images.isEmpty() ? null : images.get(0);
        String msg = "Your files are in the app now: " + files + " file(s), " + (bytes >> 20) + " MB copied.";
        if (gameRel != null)
            msg += " The game's disc image is not copied (it is big): it stays in the old folder as " + gameRel + " and the app reads it from "
                    + "there (unless you chose another game file), so keep it there"
                    + (images.size() > 1 ? "; " + (images.size() - 1) + " other disc image(s) in game/ stay there too" : "")
                    + ". The rest of the old folder is left as it was: delete it yourself once your saves look right.";
        else msg += " The old folder is left as it was: delete it yourself once your saves look right.";
        msg += " To reach your files: the Files app, WWE 2K14.";
        if (kept > 0) msg += " " + kept + " item(s) the app already had are kept in WWE 2K14 > " + UserFolder.KEPT[1] + ".";
        return new Result(true, msg, gameRel);
    }

    // (review) 0.5.x's launcher read the game from <folder>/game: an extracted copy when default.xex is there, else the first .iso at its top
    // (mobile_main.cpp RefreshGame). A disc image is several GB the phone may not have free twice: it is not copied but read from the old
    // folder through the picker's grant, as a picked game file is (LauncherActivity.folderDone). Every .iso at the top of game/ is taken out
    // of the plan; the first (the listing's order, as RefreshGame's) is the one named. An extracted folder is copied as it is (the game opens
    // its files by path: no grant can stand in for it). Returns the images left, in order.
    private static List<String> leaveImages(List<Plan> plan) {
        String g = UserFolder.ITEMS[UserFolder.GAME][1] + "/";
        List<String> left = new ArrayList<>();
        for (Plan p : plan) if (p.rel.equals(g + "default.xex")) return left;
        for (Iterator<Plan> it = plan.iterator(); it.hasNext(); ) {
            Plan p = it.next();
            if (!p.rel.startsWith(g)) continue;
            String name = p.rel.substring(g.length());
            if (name.indexOf('/') >= 0 || !name.toLowerCase(Locale.ROOT).endsWith(".iso")) continue;
            left.add(p.rel);
            it.remove();
        }
        return left;
    }

    private static Entry find(List<Entry> list, String name) {
        for (Entry e : list) if (e.name.equals(name)) return e;
        return null;
    }

    private static void walk(Source src, String rel, boolean savesTop, List<Plan> plan, List<String> dirs) throws IOException {
        List<Entry> kids = src.list(rel);
        if (kids == null) throw new IOException("cannot list " + rel);
        for (Entry e : kids) {
            if (e.name.isEmpty() || e.name.equals(".") || e.name.equals("..") || e.name.indexOf('/') >= 0 || e.name.indexOf('\\') >= 0)
                continue;  // (never a name that could leave the folder)
            if (e.name.endsWith(OLD_STAGING) || (savesTop && e.name.equals(UserFolder.CACHE))) continue;
            String r = rel + "/" + e.name;
            if (e.dir) {
                dirs.add(r);
                walk(src, r, false, plan, dirs);
            } else {
                plan.add(new Plan(r, e.size, e.mtime));
            }
        }
    }

    private static boolean whole(File stage, Plan p) {
        File f = new File(stage, p.rel);
        return f.isFile() && f.length() == p.size;
    }

    private static void keepAside(File app, int k, File t) throws IOException {
        File dir = new File(new File(app, UserFolder.KEPT[0]), UserFolder.ITEMS[k][1]);
        mkdirs(dir);
        File to = new File(dir, t.getName());
        for (int n = 2; to.exists(); n++) to = new File(dir, t.getName() + " (" + n + ")");
        if (!t.renameTo(to)) throw new IOException("could not keep " + t + " aside");
    }

    private static void deleteParts(File f) {
        File[] kids = f.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            if (k.isDirectory()) deleteParts(k);
            else if (k.getName().endsWith(PART)) k.delete();
        }
    }

    private static void mkdirs(File d) throws IOException {
        if (!d.isDirectory() && !d.mkdirs()) throw new IOException("cannot make " + d);
    }

    private static long parseLong(String s) {
        try {
            return Long.parseLong(s.trim());
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    static void deleteTree(File f) {
        if (f.isDirectory()) {
            File[] kids = f.listFiles();
            if (kids != null) for (File k : kids) deleteTree(k);
        }
        f.delete();
    }
}
