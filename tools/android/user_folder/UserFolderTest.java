// S112 APPFOLDER: UserFolder.java (the player's files: always the app's own folder; FilesProvider's ids) and FolderMigration.java (the
// one-time copy of a 0.5.x shared folder) run on the PC against the host stubs in stubs/ (tools/android/user_folder.ps1). The old folder
// is a plain PC folder read through a Source (the phone reads it through the picker's grant: LauncherActivity.treeSource). Every arm names
// what must hold for the player's data.
package io.github.jarrodfeng.wwe2k14;

import android.content.Context;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

public class UserFolderTest {
    static int fails = 0;
    static File base;

    static void check(boolean ok, String what) {
        if (!ok) {
            fails++;
            System.out.println("FAIL: " + what);
        }
    }

    static void write(File f, String s) throws IOException {
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), s.getBytes(StandardCharsets.UTF_8));
    }

    static String read(File f) throws IOException {
        return f.isFile() ? new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8) : null;
    }

    static void wipe(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) wipe(k);
        f.delete();
    }

    // The old folder as the picker's grant shows it: its listing and its files (opens counted; a planted fault can cut a file short or
    // stop after N opens).
    static final class Folder implements FolderMigration.Source {
        final File root;
        int opens = 0, failAfter = -1;
        String shortFile = null;
        Folder(File root) { this.root = root; }
        public List<FolderMigration.Entry> list(String rel) {
            File d = rel.isEmpty() ? root : new File(root, rel);
            File[] kids = d.listFiles();
            if (kids == null) return null;
            List<FolderMigration.Entry> out = new ArrayList<>();
            for (File k : kids) {
                String row = (k.isDirectory() ? "d" : "f") + "\t" + (k.isDirectory() ? 0 : k.length()) + "\t" + k.lastModified() + "\t" + k.getName();
                out.add(FolderMigration.parseRow(row));  // (the phone's rows go through the same parse)
            }
            return out;
        }
        public InputStream open(String rel) throws IOException {
            if (failAfter >= 0 && opens >= failAfter) throw new IOException("planted: the grant went away");
            opens++;
            InputStream in = new FileInputStream(new File(root, rel));
            if (rel.equals(shortFile)) {
                byte[] all = in.readAllBytes();
                in.close();
                return new java.io.ByteArrayInputStream(all, 0, all.length / 2);
            }
            return in;
        }
    }

    // A phone that ran 0.5.x with its files in Download/WWE 2K14: the app's own folder holds only its shader cache and settings.
    static Context phone(String name) throws IOException {
        File root = new File(base, name);
        wipe(root);
        Context c = new Context();
        c.externalFilesDir = new File(root, "app");
        c.filesDir = new File(root, "internal");
        c.externalFilesDir.mkdirs();
        write(new File(appSave(c), "cache/shaders/a.bin"), "shader cache");
        write(new File(c.externalFilesDir, "launcher_settings.json"), "{}");
        return c;
    }

    static File oldFolder(Context c) throws IOException {
        File r = new File(c.externalFilesDir.getParentFile(), "storage/Download/WWE 2K14");
        write(new File(r, ".wwe2k14-root"), "WWE 2K14 files folder");
        write(new File(r, "saves/content/0000/545408B2/00000001/save.dat"), "our save");
        write(new File(r, "saves/keybinds.toml"), "keys");
        write(new File(r, "saves/content.moving/half.dat"), "0.5.x's stopped copy");
        write(new File(r, "mods/superstars/pack.json"), "our pack");
        write(new File(r, "mods/music/library/song.mp3"), "a song");
        write(new File(r, "dlc/pack1"), "dlc 1");
        write(new File(r, "game/game.iso"), "iso");
        write(new File(r, "screenshots/photo.png"), "photo");
        write(new File(r, "logos/2K14_LOGO1.jpeg"), "logo 1's picked file");
        new File(r, "mods/empty").mkdirs();
        write(new File(c.externalFilesDir, "user_folder.txt"), r.getAbsolutePath() + "\n");
        return r;
    }

    static File appSave(Context c) { return new File(c.externalFilesDir, ".local/share/wwe2k14"); }

    static int count(File f) {
        if (f.isFile()) return 1;
        File[] kids = f.listFiles();
        int n = 0;
        if (kids != null) for (File k : kids) n += count(k);
        return n;
    }

    static void landed(Context c, String arm) throws IOException {
        File a = c.externalFilesDir;
        check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), arm + ": the save landed in the save folder");
        check("keys".equals(read(new File(appSave(c), "keybinds.toml"))), arm + ": the keybinds landed with it");
        check("shader cache".equals(read(new File(appSave(c), "cache/shaders/a.bin"))), arm + ": the app's shader cache is untouched");
        check("our pack".equals(read(new File(a, "mods/superstars/pack.json"))), arm + ": mods landed");
        check("a song".equals(read(new File(a, "mods/music/library/song.mp3"))), arm + ": songs landed");
        check(new File(a, "mods/empty").isDirectory(), arm + ": an empty folder came too");
        check("dlc 1".equals(read(new File(a, "dlc/pack1"))), arm + ": dlc landed");
        // (review) the disc image is not copied: it stays in the old folder and is read from there (FolderMigration.Result.gameRel)
        check(!new File(a, "game/game.iso").exists() && !new File(a, FolderMigration.STAGE + "/game/game.iso").exists(),
                arm + ": the disc image is not copied");
        check("photo".equals(read(new File(a, "WWE 2K14/photo.png"))), arm + ": screenshots landed in photo mode's folder");
        check("logo 1's picked file".equals(read(new File(a, "logos/2K14_LOGO1.jpeg"))), arm + ": logos landed");
        check(!new File(appSave(c), "content.moving").exists(), arm + ": 0.5.x's stopped copy is not copied");
        check(UserFolder.state(c).equals("app") && "app".equals(UserFolder.choice(c)), arm + ": the choice is the app");
        check(!new File(a, FolderMigration.STAGE).exists() && !new File(a, FolderMigration.JOURNAL).exists(), arm + ": no staging, no journal");
    }

    static void untouched(File old, String arm) throws IOException {
        check("our save".equals(read(new File(old, "saves/content/0000/545408B2/00000001/save.dat"))) && "iso".equals(read(new File(old, "game/game.iso")))
                && count(old) == 10, arm + ": the old folder is left as it was (" + count(old) + " of 10 files)");
    }

    public static void main(String[] args) throws Exception {
        base = Files.createTempDirectory("wwe2k14_user_folder_test").toFile();
        try {
            run();
        } finally {
            wipe(base);
        }
        System.out.println(fails == 0 ? "user_folder: all arms pass" : "user_folder: " + fails + " failure(s)");
        System.exit(fails == 0 ? 0 : 1);
    }

    static void run() throws Exception {
        // 1. A fresh install (never chosen) and a 0.5.x player who kept the app folder: the app's own folder, no screen; the game's flags.
        {
            Context c = phone("fresh");
            check(UserFolder.state(c).equals("app") && UserFolder.oldShared(c) == null, "1: a fresh install is app (no copy screen)");
            check(UserFolder.root(c).equals(c.externalFilesDir), "1: the root is the app's folder");
            List<String> a = new ArrayList<>();
            UserFolder.addGameArgs(c, a);
            check(a.contains("--user_data_root=" + appSave(c).getAbsolutePath()), "1: --user_data_root = the SDK's default " + a);
            check(a.contains("--cache_root=" + new File(appSave(c), "cache").getAbsolutePath()), "1: --cache_root " + a);
            check(a.contains("--wwe2k14_photo_dir=" + new File(c.externalFilesDir, "WWE 2K14").getAbsolutePath()), "1: photo dir " + a);
            List<String> own = new ArrayList<>(java.util.Arrays.asList("--user_data_root=/x"));
            UserFolder.addGameArgs(c, own);
            check(own.size() == 1, "1: a run that names its own save gets nothing added " + own);
            // S115 SLOTPHONE: a launcher run on a save slot keeps its slot and shared root, and gets the shared caches and photos
            String slotDir = new File(appSave(c), "slots/01").getAbsolutePath(), shared = appSave(c).getAbsolutePath();
            List<String> slot = new ArrayList<>(java.util.Arrays.asList("--user_data_root=" + slotDir, "--wwe2k14_shared_root=" + shared));
            UserFolder.addGameArgs(c, slot);
            check(slot.size() == 4 && slot.get(0).equals("--user_data_root=" + slotDir)
                    && slot.contains("--cache_root=" + new File(appSave(c), "cache").getAbsolutePath())
                    && slot.contains("--wwe2k14_photo_dir=" + new File(c.externalFilesDir, "WWE 2K14").getAbsolutePath()),
                    "1: a slot run gets the shared cache and photos, no second save folder " + slot);
            write(new File(c.externalFilesDir, "user_folder.txt"), "app\n");
            check(UserFolder.state(c).equals("app"), "1: a 0.5.x 'app' choice is app");
        }
        // 2. A 0.5.x shared folder: state migrate; every path is still the app's own (nothing reads the old folder by path).
        {
            Context c = phone("migrate_state");
            File old = oldFolder(c);
            check(UserFolder.state(c).equals("migrate") && old.getAbsolutePath().equals(UserFolder.oldShared(c)), "2: a shared choice is migrate");
            check(UserFolder.root(c).equals(c.externalFilesDir) && UserFolder.saves(c).equals(appSave(c)), "2: root and saves are the app's");
        }
        // 3. The copy: every file lands in the app's layout, the old folder is unchanged, the choice is the app.
        {
            Context c = phone("copy");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            check(FolderMigration.begin(a, "content://tree/old", "primary:Download/WWE 2K14"), "3: begin");
            long[] last = {0, 0};
            FolderMigration.Result r = FolderMigration.run(a, new Folder(old), (done, total) -> { last[0] = done; last[1] = total; });
            check(r.ok, "3: the copy succeeds: " + r.message);
            check(last[1] > 0 && last[0] == last[1], "3: the progress reaches its total " + last[0] + "/" + last[1]);
            check("game/game.iso".equals(r.gameRel) && r.message.contains("game/game.iso"), "3: the disc image is named for the launcher: " + r.gameRel);
            landed(c, "3");
            untouched(old, "3");
        }
        // 4. (planted) The grant goes away after 3 files: nothing is installed, the choice stays; the next run continues and reads only what
        //    is missing.
        {
            Context c = phone("resume");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            FolderMigration.begin(a, "content://tree/old", "primary:Download/WWE 2K14");
            Folder f = new Folder(old);
            f.failAfter = 3;
            FolderMigration.Result r = FolderMigration.run(a, f, null);
            check(!r.ok, "4: a stopped copy fails: " + r.message);
            check(UserFolder.state(c).equals("migrate"), "4: the choice is still the old folder (the screen comes again)");
            check(!new File(a, "mods").exists() && !new File(appSave(c), "content").exists(), "4: nothing is installed before the copy is whole");
            check(FolderMigration.journal(a).size() == 2, "4: the journal waits to continue");
            check(FolderMigration.begin(a, "content://tree/old", "primary:Download/WWE 2K14"), "4: begin again (same folder)");
            Folder g = new Folder(old);
            FolderMigration.Result r2 = FolderMigration.run(a, g, null);
            check(r2.ok, "4: the second run succeeds: " + r2.message);
            check(g.opens == 7 - 3, "4: the second run read only the 4 of 7 files the first had not (" + g.opens + " opens; the disc image never)");
            check("game/game.iso".equals(r2.gameRel), "4: the resumed copy names the disc image too");
            landed(c, "4");
            untouched(old, "4");
        }
        // 5. (planted) A file shorter than its listing: refused, nothing installed, no part left in the staging.
        {
            Context c = phone("short");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            FolderMigration.begin(a, "t", "id");
            Folder f = new Folder(old);
            f.shortFile = "dlc/pack1";
            FolderMigration.Result r = FolderMigration.run(a, f, null);
            check(!r.ok && r.message.contains("dlc/pack1"), "5: a short file stops the copy, named: " + r.message);
            check(!new File(a, "dlc").exists(), "5: nothing installed");
            check(!new File(a, FolderMigration.STAGE + "/dlc/pack1").exists() && !new File(a, FolderMigration.STAGE + "/dlc/pack1" + FolderMigration.PART).exists(),
                    "5: the short file is neither staged nor left as a part");
            check(UserFolder.state(c).equals("migrate"), "5: the choice stays");
        }
        // 6. A name the app already has: the app's copy is kept aside (shown in the Files app), the old folder's takes its place.
        {
            Context c = phone("kept");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            write(new File(a, "mods/superstars/pack.json"), "the app's pack");
            write(new File(a, "mods/other/x.txt"), "the app's other mod");
            FolderMigration.begin(a, "t", "id");
            FolderMigration.Result r = FolderMigration.run(a, new Folder(old), null);
            check(r.ok && r.message.contains(UserFolder.KEPT[1]), "6: ok and the kept item is said: " + r.message);
            check("our pack".equals(read(new File(a, "mods/superstars/pack.json"))), "6: the old folder's pack is in place");
            check("the app's pack".equals(read(new File(a, UserFolder.KEPT[0] + "/mods/superstars/pack.json"))), "6: the app's pack is kept aside");
            check("the app's other mod".equals(read(new File(a, "mods/other/x.txt"))), "6: a name only the app has stays");
            check(new File(a, UserFolder.KEPT[0] + "/mods/superstars").equals(UserFolder.fileFor(a, UserFolder.KEPT[1] + "/mods/superstars")),
                    "6: the kept folder is reachable through the Files app");
        }
        // 7. The wrong folder (none of the six in it): refused, nothing written.
        {
            Context c = phone("wrong");
            oldFolder(c);
            File other = new File(base, "wrong/storage/Pictures");
            write(new File(other, "Screenshots/phone.png"), "the phone's own");
            File a = c.externalFilesDir;
            FolderMigration.begin(a, "t2", "id2");
            FolderMigration.Result r = FolderMigration.run(a, new Folder(other), null);
            check(!r.ok, "7: a folder with none of ours is refused: " + r.message);
            check(UserFolder.state(c).equals("migrate") && !new File(a, "mods").exists(), "7: nothing changed");
            check("the phone's own".equals(read(new File(other, "Screenshots/phone.png"))), "7: the picked folder is untouched");
        }
        // 8. A kill during the install (the journal says copied, part of the staging already in place): the next run finishes it with
        //    no reading at all.
        {
            Context c = phone("install_resume");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            File stage = new File(a, FolderMigration.STAGE);
            write(new File(stage, "dlc/pack1"), "dlc 1");
            write(new File(stage, "mods/superstars/pack.json"), "our pack");
            write(new File(a, "game/game.iso"), "iso");  // (already renamed into place before the kill)
            write(new File(a, FolderMigration.JOURNAL), "t\nid\ncopied\nfiles 3\nbytes 17\n");
            Folder never = new Folder(old);
            never.failAfter = 0;
            FolderMigration.Result r = FolderMigration.run(a, never, null);
            check(r.ok && r.message.contains("3 file(s)"), "8: the install finishes: " + r.message);
            check("dlc 1".equals(read(new File(a, "dlc/pack1"))) && "our pack".equals(read(new File(a, "mods/superstars/pack.json")))
                    && "iso".equals(read(new File(a, "game/game.iso"))), "8: every staged entry is in place");
            check(!new File(a, UserFolder.KEPT[0]).exists(), "8: nothing was kept aside");
            check(UserFolder.state(c).equals("app") && !stage.exists(), "8: committed, staging gone");
        }
        // 9. START WITHOUT THEM: the choice is the app, the old folder untouched, a stopped copy's staging goes.
        {
            Context c = phone("skip");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            write(new File(a, FolderMigration.STAGE + "/dlc/pack1"), "dlc 1");
            write(new File(a, FolderMigration.JOURNAL), "t\nid\n");
            FolderMigration.Result r = FolderMigration.skip(a);
            check(r.ok && UserFolder.state(c).equals("app"), "9: skipped: " + r.message);
            check(!new File(a, FolderMigration.STAGE).exists() && FolderMigration.journal(a).isEmpty(), "9: staging and journal gone");
            check(!new File(a, "dlc").exists(), "9: nothing copied");
            untouched(old, "9");
        }
        // 10. Another folder picked than the one a stopped copy started from: what was staged from the first is dropped.
        {
            Context c = phone("other_source");
            File a = c.externalFilesDir;
            write(new File(a, FolderMigration.STAGE + "/dlc/stale"), "from the first folder");
            write(new File(a, FolderMigration.JOURNAL), "t1\nid1\n");
            check(FolderMigration.begin(a, "t2", "id2"), "10: begin");
            check(!new File(a, FolderMigration.STAGE + "/dlc/stale").exists(), "10: the first folder's staging is dropped");
            check(FolderMigration.journal(a).get(0).equals("t2"), "10: the journal names the second");
        }
        // 11. FilesProvider's ids: each shown folder is its app folder; nothing outside them, the shader cache never.
        {
            File a = new File(base, "ids/app");
            check(new File(a, ".local/share/wwe2k14/content/x.dat").equals(UserFolder.fileFor(a, "saves/content/x.dat")), "11: saves/...");
            check(new File(a, ".local/share/wwe2k14").equals(UserFolder.fileFor(a, "saves")), "11: saves itself");
            check(new File(a, "WWE 2K14/p.png").equals(UserFolder.fileFor(a, "screenshots/p.png")), "11: screenshots = photo mode's folder");
            check(new File(a, "mods/titantron/12.bik2").equals(UserFolder.fileFor(a, "mods/titantron/12.bik2")), "11: mods/...");
            // (review) only the ids FilesProvider hands out: "saves/" named the save folder itself, which delete / rename then took
            check(UserFolder.fileFor(a, "mods//titantron/./12.bik2") == null && UserFolder.fileFor(a, "saves/") == null
                    && UserFolder.fileFor(a, "saves/.") == null && UserFolder.fileFor(a, "mods/x/") == null, "11: an id not in its one form is refused");
            check(UserFolder.fileFor(a, "saves/cache") == null && UserFolder.fileFor(a, "saves/cache/shaders/a.bin") == null, "11: the cache is never named");
            check(UserFolder.fileFor(a, "saves/cachefile") != null, "11: a name that only starts with cache is a name");
            check(UserFolder.fileFor(a, "mods/../../launcher_settings.json") == null, "11: .. is refused");
            check(UserFolder.fileFor(a, "..") == null && UserFolder.fileFor(a, "logs/launcher.log") == null, "11: the app's own files are not named");
            check(UserFolder.fileFor(a, UserFolder.DOC_TOP) == null, "11: the top is no file");
            check(UserFolder.fileFor(a, "mods\\x") == null, "11: a backslash is refused");
        }
        // 13. (review) An extracted game folder (default.xex in game/): copied whole, disc images too; no image named.
        {
            Context c = phone("extracted");
            File old = oldFolder(c);
            write(new File(old, "game/default.xex"), "xex");
            File a = c.externalFilesDir;
            FolderMigration.begin(a, "t", "id");
            FolderMigration.Result r = FolderMigration.run(a, new Folder(old), null);
            check(r.ok && r.gameRel == null, "13: ok, no image left behind: " + r.message);
            check("xex".equals(read(new File(a, "game/default.xex"))) && "iso".equals(read(new File(a, "game/game.iso"))), "13: the game folder landed whole");
        }
        // 14. (review) START WITHOUT THEM after a kill during the install (journal "copied", part already in place): the verified copy is
        //     finished, never left half in place.
        {
            Context c = phone("skip_after_copied");
            oldFolder(c);
            File a = c.externalFilesDir;
            write(new File(a, FolderMigration.STAGE + "/dlc/pack1"), "dlc 1");
            write(new File(a, "mods/superstars/pack.json"), "our pack");  // (already renamed into place before the kill)
            write(new File(a, FolderMigration.JOURNAL), "t\nid\ncopied\nfiles 2\nbytes 13\ngame game/game.iso\n");
            FolderMigration.Result r = FolderMigration.skip(a);
            check(r.ok && UserFolder.state(c).equals("app"), "14: committed: " + r.message);
            check("dlc 1".equals(read(new File(a, "dlc/pack1"))), "14: the rest of the verified copy is in place");
            check("game/game.iso".equals(r.gameRel), "14: the disc image is named");
            check(!new File(a, FolderMigration.STAGE).exists() && FolderMigration.journal(a).isEmpty(), "14: staging and journal gone");
            check(UserFolder.declined(c) == null, "14: the old files are in: no old folder left on record");
        }
        // 15. (S112 FOLDERPOP review, the coordinator's call: a mistaken START FRESH never costs the old files) START FRESH keeps the old
        //     folder on record (state "app": no card), and a later copy from SAVES (COPY MY OLD FILES: the same begin / run) lands every
        //     file and ends the record.
        {
            Context c = phone("skip_then_later");
            File old = oldFolder(c);
            File a = c.externalFilesDir;
            FolderMigration.Result r = FolderMigration.skip(a);
            check(r.ok && UserFolder.state(c).equals("app"), "15: skipped, state app (no card): " + r.message);
            check(old.getAbsolutePath().equals(UserFolder.declined(c)), "15: the old folder stays on record: " + UserFolder.declined(c));
            untouched(old, "15");
            check(FolderMigration.begin(a, "t", "id"), "15: the later copy begins");
            FolderMigration.Result r2 = FolderMigration.run(a, new Folder(old), null);
            check(r2.ok, "15: the later copy ran: " + r2.message);
            landed(c, "15");
            check(UserFolder.declined(c) == null, "15: the record ends with the copy");
            untouched(old, "15 after");
        }
        // 12. The picker's rows.
        {
            FolderMigration.Entry e = FolderMigration.parseRow("f\t12\t345\tname\twith tab");
            check(e != null && !e.dir && e.size == 12 && e.mtime == 345 && e.name.equals("name\twith tab"), "12: a file row");
            FolderMigration.Entry d = FolderMigration.parseRow("d\t0\t0\tmods");
            check(d != null && d.dir && d.name.equals("mods"), "12: a folder row");
            check(FolderMigration.parseRow("x\t1\t2\tn") == null && FolderMigration.parseRow("f\tq\t2\tn") == null
                    && FolderMigration.parseRow("f\t1\t2\t") == null && FolderMigration.parseRow(null) == null, "12: malformed rows refused");
        }
    }
}
