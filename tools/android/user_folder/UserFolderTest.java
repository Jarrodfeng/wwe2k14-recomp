// S113 ANDSTORE review: UserFolder.java's move of the player's files (saves, mods, DLC, game folder, photos) run on the PC against the
// host stubs in stubs/ (tools/android/user_folder.ps1). Every arm names what must hold for the player's data. On one PC volume every
// rename succeeds, so the copy path (Android/data is its own mount on the phone) is not reached here.
package io.github.jarrodfeng.wwe2k14;

import android.content.Context;
import android.net.Uri;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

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

    // A fresh phone: the app's own folder with a save (and its shader cache), mods, DLC, a game folder and photos.
    static Context phone(String name) throws IOException {
        File root = new File(base, name);
        wipe(root);
        Context c = new Context();
        c.externalFilesDir = new File(root, "app");
        c.filesDir = new File(root, "internal");
        c.externalFilesDir.mkdirs();
        Environment.storage = new File(root, "storage");
        Environment.manager = true;
        File save = new File(c.externalFilesDir, ".local/share/wwe2k14");
        write(new File(save, "content/0000/545408B2/00000001/save.dat"), "our save");
        write(new File(save, "cache/shaders/a.bin"), "shader cache");
        write(new File(save, "keybinds.toml"), "keys");
        write(new File(c.externalFilesDir, "mods/superstars/pack.json"), "our pack");
        write(new File(c.externalFilesDir, "dlc/pack1"), "dlc 1");
        write(new File(c.externalFilesDir, "game/game.iso"), "iso");
        write(new File(c.externalFilesDir, "WWE 2K14/photo.png"), "photo");
        write(new File(c.externalFilesDir, "logos/2K14_LOGO1.jpeg"), "logo 1's picked file");  // S113 ANDLOGO review: the logos item
        write(new File(c.externalFilesDir, "launcher_settings.json"), "{}");
        return c;
    }

    static File appSave(Context c) { return new File(c.externalFilesDir, ".local/share/wwe2k14"); }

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
        // 1. Never chosen: the app's own folder, the SDK's default layout; the game's flags equal the defaults.
        {
            Context c = phone("unasked");
            check(UserFolder.state(c).equals("unasked"), "1: a phone that never chose is unasked");
            check(UserFolder.saves(c).equals(appSave(c)), "1: the save folder is <app>/.local/share/wwe2k14");
            java.util.List<String> a = new java.util.ArrayList<>();
            UserFolder.addGameArgs(c, a);
            check(a.contains("--user_data_root=" + appSave(c).getAbsolutePath()), "1: --user_data_root = the SDK's default " + a);
            check(a.contains("--cache_root=" + new File(appSave(c), "cache").getAbsolutePath()), "1: --cache_root = the SDK's default " + a);
            check(a.contains("--wwe2k14_photo_dir=" + new File(c.externalFilesDir, "WWE 2K14").getAbsolutePath()), "1: photo dir " + a);
            java.util.List<String> own = new java.util.ArrayList<>(java.util.Arrays.asList("--user_data_root=/x"));
            UserFolder.addGameArgs(c, own);
            check(own.size() == 1, "1: a run that names its own save gets nothing added " + own);
        }
        // 2. Into Download/WWE 2K14: every item arrives under its shared name, the shader cache stays private, the choice is written.
        {
            Context c = phone("to_shared");
            File r = UserFolder.defaultDir();
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(res.ok, "2: the move succeeds: " + res.message);
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "2: the save arrived");
            check("keys".equals(read(new File(r, "saves/keybinds.toml"))), "2: the keybinds arrived with the save");
            check(!new File(r, "saves/cache").exists(), "2: the shader cache did not move");
            check("shader cache".equals(read(new File(appSave(c), "cache/shaders/a.bin"))), "2: the shader cache stays in the app");
            check(!new File(appSave(c), "content").exists(), "2: the save left the app");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "2: mods arrived");
            check("dlc 1".equals(read(new File(r, "dlc/pack1"))), "2: dlc arrived");
            check("iso".equals(read(new File(r, "game/game.iso"))), "2: the game folder arrived");
            check("photo".equals(read(new File(r, "screenshots/photo.png"))), "2: photos arrived");
            check("logo 1's picked file".equals(read(new File(r, "logos/2K14_LOGO1.jpeg"))), "2: the kept logo originals arrived");
            check("{}".equals(read(new File(c.externalFilesDir, "launcher_settings.json"))), "2: the app's own files stay");
            check(UserFolder.state(c).equals("shared") && UserFolder.root(c).equals(r), "2: the choice is the shared folder");
            check(UserFolder.moving(c) == null, "2: no journal left");
            // 3. And back into the app: the same layout as before the first move.
            UserFolder.Result back = UserFolder.move(c, null, false, null);
            check(back.ok, "3: the move back succeeds: " + back.message);
            check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), "3: the save is back");
            check("our pack".equals(read(new File(c.externalFilesDir, "mods/superstars/pack.json"))), "3: mods are back");
            check("photo".equals(read(new File(c.externalFilesDir, "WWE 2K14/photo.png"))), "3: photos are back");
            check("logo 1's picked file".equals(read(new File(c.externalFilesDir, "logos/2K14_LOGO1.jpeg"))), "3: the logo originals are back");
            check(UserFolder.state(c).equals("app"), "3: the choice is the app");
            check(!new File(r, "saves").exists() && !new File(r, "mods").exists(), "3: nothing of ours is left in the shared folder");
        }
        // 4. A folder that already holds a save: refused, nothing changed.
        {
            Context c = phone("save_conflict");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "saves/content/other.dat"), "another save");
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(!res.ok, "4: a second save stops the move");
            check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), "4: our save is untouched");
            check("our pack".equals(read(new File(c.externalFilesDir, "mods/superstars/pack.json"))), "4: our mods are untouched");
            check("another save".equals(read(new File(r, "saves/content/other.dat"))), "4: the other save is untouched");
            check(!new File(r, "saves/content/0000").exists(), "4: the saves were not merged");
            check(UserFolder.choice(c) == null && UserFolder.moving(c) == null, "4: no choice, no journal");
        }
        // 5. (decision 7) Never a merge: mods and dlc in both places stop the move before anything changes, naming both.
        {
            Context c = phone("name_in_both");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "mods/superstars/other.json"), "their pack");
            write(new File(r, "dlc/pack9"), "their dlc");
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(!res.ok && res.message.contains("mods") && res.message.contains("dlc"), "5: both named, refused: " + res.message);
            check(!new File(r, "mods/superstars/pack.json").exists() && !new File(r, "saves").exists(), "5: nothing moved");
            check("our pack".equals(read(new File(c.externalFilesDir, "mods/superstars/pack.json"))), "5: ours stays in the app");
            check(UserFolder.choice(c) == null && UserFolder.moving(c) == null, "5: no choice, no journal");
        }
        // 6. A folder inside the one the files are in now: refused.
        {
            Context c = phone("inside");
            UserFolder.Result res = UserFolder.move(c, new File(c.externalFilesDir, "sub"), false, null);
            check(!res.ok, "6: a target inside the app's folder is refused");
            check(UserFolder.choice(c) == null, "6: no choice written");
        }
        // 7. (review, planted) The choice cannot be written after the renames: everything is put back, nothing is stranded at the target.
        {
            Context c = phone("commit_fails");
            new File(c.externalFilesDir, "user_folder.txt.tmp").mkdirs();  // writeLine's .tmp is a folder: the choice cannot be written
            File r = new File(Environment.storage, "Games");
            UserFolder.Result res = UserFolder.move(c, r, false, null);
            check(!res.ok, "7: a choice that cannot be written fails the move");
            check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), "7: the save is back in the app");
            check("our pack".equals(read(new File(c.externalFilesDir, "mods/superstars/pack.json"))), "7: the mods are back in the app");
            check(!new File(r, "saves/content").exists() && !new File(r, "mods").exists(), "7: nothing is stranded in the target");
            check(UserFolder.choice(c) == null && UserFolder.moving(c) == null, "7: no choice, no journal");
        }
        // 8. (review, planted) A resume whose move already ended (its journal is gone) changes nothing: never a second run of a move
        //    with the save check skipped.
        {
            Context c = phone("resume_ended");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "saves/content/other.dat"), "another save");
            UserFolder.Result res = UserFolder.move(c, r, true, null);
            check(!new File(r, "saves/content/0000").exists(), "8: no journal: the two saves are not merged");
            check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), "8: our save is untouched");
            check(UserFolder.choice(c) == null && UserFolder.moving(c) == null, "8: no choice, no journal (" + res.message + ")");
        }
        // 9. A move the app was killed in (journal present, part of it arrived): the next start finishes it.
        {
            Context c = phone("resume_killed");
            File r = new File(Environment.storage, "Games");
            // the journal of a move that took on every item, killed with the mods renamed, the dlc copied whole (its original not yet
            // deleted) and the save's copy half made
            write(new File(c.externalFilesDir, "user_folder_move.txt"), r.getAbsolutePath() + "\nitem 0\nitem 1\nitem 2\nitem 3\nitem 4\n");
            r.mkdirs();
            check(new File(c.externalFilesDir, "mods").renameTo(new File(r, "mods")), "9: setup (mods already arrived)");
            write(new File(r, "dlc/pack1"), "dlc 1");
            write(new File(r, "saves/content.moving/half.dat"), "half a copy");  // a copy the kill stopped
            check(UserFolder.state(c).equals("moving"), "9: an unfinished move reads as moving");
            UserFolder.Result res = UserFolder.move(c, r, true, null);
            check(res.ok && !res.message.contains("used as they are"), "9: the resume succeeds (ours, not found): " + res.message);
            check("our save".equals(read(new File(r, "saves/content/0000/545408B2/00000001/save.dat"))), "9: the save arrived");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "9: the mods that arrived before are kept");
            check(!new File(r, "saves/content.moving").exists(), "9: the stopped copy is cleared");
            check("dlc 1".equals(read(new File(r, "dlc/pack1"))), "9: the dlc that arrived before is kept");
            check(!new File(c.externalFilesDir, "dlc").exists(), "9: (decision 8) its original is deleted, not left behind");
            check(UserFolder.state(c).equals("shared") && UserFolder.moving(c) == null, "9: the choice is the shared folder, no journal");
        }
        // 10. The picker's answer as a path.
        {
            Context c = phone("tree");
            StorageManager sm = new StorageManager();
            File card = new File(base, "card");
            sm.volumes.add(new StorageVolume("1234-ABCD", card));
            c.storageManager = sm;
            String ext = "com.android.externalstorage.documents";
            check(new File(Environment.storage, "Download/WWE 2K14").equals(UserFolder.fromTree(c, new Uri(ext, "primary:Download/WWE 2K14"))), "10: primary");
            check(Environment.storage.equals(UserFolder.fromTree(c, new Uri(ext, "primary:"))), "10: primary root");
            check(new File(Environment.storage, "Documents/x").equals(UserFolder.fromTree(c, new Uri(ext, "home:x"))), "10: home");
            check(new File(card, "Games").equals(UserFolder.fromTree(c, new Uri(ext, "1234-ABCD:Games"))), "10: an SD card");
            check(UserFolder.fromTree(c, new Uri("com.android.providers.downloads.documents", "msf:12")) == null, "10: the Downloads provider is refused");
            check(UserFolder.fromTree(c, new Uri(ext, "nocolon")) == null, "10: an id without a volume is refused");
        }
        // 11. (decision 6) A picked folder is never the root: Pictures (with the phone's own Screenshots, and on a case-insensitive disk
        //     "screenshots" is that folder) gets Pictures/WWE 2K14; there and back, the phone's screenshots are never touched.
        {
            Context c = phone("picked_pictures");
            File pictures = new File(Environment.storage, "Pictures");
            write(new File(pictures, "Screenshots/phone.png"), "the phone's own screenshot");
            File r = UserFolder.rootFor(pictures);
            check(r.equals(new File(pictures, "WWE 2K14")), "11: the root is Pictures/WWE 2K14: " + r);
            check(UserFolder.move(c, r, false, null).ok, "11: the move there succeeds");
            check("photo".equals(read(new File(r, "screenshots/photo.png"))), "11: our photos are in our own folder");
            check(UserFolder.rootFor(r).equals(r), "11: our own folder (the marker) picked again is the root itself");
            check(UserFolder.rootFor(UserFolder.defaultDir()).equals(new File(UserFolder.defaultDir(), "WWE 2K14")),
                    "11: a folder without the marker gets one inside");
            check(UserFolder.move(c, null, false, null).ok, "11: the move back succeeds");
            check("the phone's own screenshot".equals(read(new File(pictures, "Screenshots/phone.png"))), "11: the phone's screenshots stay");
            check("photo".equals(read(new File(c.externalFilesDir, "WWE 2K14/photo.png"))), "11: our photos are back");
        }
        // 12. (decision 7) Ours empty (a fresh install), the target holding a files folder of ours: used as it is.
        {
            Context c = phone("reinstall");
            for (String n : new String[] {"mods", "dlc", "game", "WWE 2K14"}) wipe(new File(c.externalFilesDir, n));
            wipe(new File(appSave(c), "content"));
            new File(appSave(c), "keybinds.toml").delete();
            File r = UserFolder.defaultDir();
            write(new File(r, ".wwe2k14-root"), "x");
            write(new File(r, "saves/content/old.dat"), "the old save");
            write(new File(r, "mods/superstars/pack.json"), "the old pack");
            UserFolder.Result res = UserFolder.move(c, UserFolder.rootFor(r), false, null);
            check(res.ok && res.message.contains("used as they are"), "12: the folder is taken as it is: " + res.message);
            check("the old save".equals(read(new File(r, "saves/content/old.dat"))) && UserFolder.saves(c).equals(new File(r, "saves")),
                    "12: its save is the save");
            check("the old pack".equals(read(new File(r, "mods/superstars/pack.json"))), "12: its mods are the mods");
        }
        // 13. (decision 8) A start after a kill between the choice and the deletion of the originals: the journal's list is deleted, said.
        {
            Context c = phone("cleanup");
            File r = new File(Environment.storage, "Games");
            write(new File(r, "mods/superstars/pack.json"), "our pack");
            write(new File(c.externalFilesDir, "user_folder.txt"), r.getAbsolutePath() + "\n");
            File old = new File(c.externalFilesDir, "mods");
            write(new File(c.externalFilesDir, "user_folder_move.txt"), r.getAbsolutePath() + "\nitem 1\ndelete " + old.getAbsolutePath() + "\n");
            check(UserFolder.state(c).equals("moving"), "13: reads as moving until the clean-up ran");
            UserFolder.Result res = UserFolder.move(c, r, true, null);
            check(res.ok && res.message.contains("cleaning up"), "13: the clean-up is said: " + res.message);
            check(!old.exists(), "13: the original left behind is deleted");
            check("our pack".equals(read(new File(r, "mods/superstars/pack.json"))), "13: the moved copy is untouched");
            check("our save".equals(read(new File(appSave(c), "content/0000/545408B2/00000001/save.dat"))), "13: nothing unlisted is touched");
            check(UserFolder.moving(c) == null && UserFolder.state(c).equals("shared"), "13: no journal, the choice stands");
        }
    }
}
