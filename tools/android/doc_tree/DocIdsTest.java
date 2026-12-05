// S112 FOLDERPICK: DocIds.java's rules (the player's files folder through Android's folder picker) on the PC (tools/android/doc_tree.ps1).
// Every arm names what must hold: nothing outside the folder is ever named, an old 0.5.x folder maps to the id the picker opens at.
package io.github.jarrodfeng.wwe2k14;

public class DocIdsTest {
    static int fails = 0, checks = 0;

    static void eq(String got, String want, String what) {
        checks++;
        if (got == null ? want != null : !got.equals(want)) {
            fails++;
            System.out.println("FAIL: " + what + ": got " + got + ", want " + want);
        }
    }

    public static void main(String[] args) {
        // 1. One form for a path inside the folder; ".." and backslashes are refused (they could name a file outside it).
        eq(DocIds.normalize("mods/titantron/12.bik2"), "mods/titantron/12.bik2", "a plain path stays");
        eq(DocIds.normalize("/mods//titantron/./12.bik2/"), "mods/titantron/12.bik2", "empty and . segments go");
        eq(DocIds.normalize(""), "", "the folder itself");
        eq(DocIds.normalize("mods/../../x"), null, ".. is refused");
        eq(DocIds.normalize(".."), null, "a lone .. is refused");
        eq(DocIds.normalize("mods\\x"), null, "a backslash is refused");
        eq(DocIds.normalize("a\0b"), null, "a NUL is refused");
        eq(DocIds.normalize("..hidden/x"), "..hidden/x", "a name that only starts with .. is a name");

        // 2. Document ids: the folder's id + "/" + the path; a volume root's id has no slash after the colon.
        final String root = "primary:Download/WWE 2K14";
        eq(DocIds.childId(root, "saves/content/a.dat"), "primary:Download/WWE 2K14/saves/content/a.dat", "a file in the folder");
        eq(DocIds.childId(root, ""), root, "the folder itself");
        eq(DocIds.childId("primary:", "WWE 2K14"), "primary:WWE 2K14", "a folder at the volume's root");
        eq(DocIds.childId("1234-ABCD:Games", "x"), "1234-ABCD:Games/x", "a card");
        eq(DocIds.childId(root, "../Pictures/a.png"), null, "never outside the folder");
        eq(DocIds.childId("no-colon", "x"), null, "an id that is not the storage provider's");

        // 3. Back from an id: inside or not.
        eq(DocIds.relOf(root, root + "/mods/a"), "mods/a", "inside");
        eq(DocIds.relOf(root, root), "", "the folder itself");
        eq(DocIds.relOf(root, "primary:Download/WWE 2K14 old/a"), null, "a sibling whose name starts the same is not inside");
        eq(DocIds.relOf("primary:", "primary:x/y"), "x/y", "under a volume root");

        // 4. Parent and name.
        eq(DocIds.parentOf("mods/titantron/12.bik2"), "mods/titantron", "parent");
        eq(DocIds.parentOf("mods"), "", "a top-level name's parent is the folder");
        eq(DocIds.parentOf(""), null, "the folder has no parent here");
        eq(DocIds.nameOf("mods/titantron/12.bik2"), "12.bik2", "name");

        // 5. The files folder for a picked folder (UserFolder.rootFor's rule): ours when it holds the marker, else WWE 2K14 inside it.
        eq(DocIds.filesRootFor("primary:Download/WWE 2K14", true), "primary:Download/WWE 2K14", "a 0.5.x folder is kept as it is");
        eq(DocIds.filesRootFor("primary:Download", false), "primary:Download/WWE 2K14", "Download gets a WWE 2K14 folder");
        eq(DocIds.filesRootFor("primary:", false), "primary:WWE 2K14", "the storage's root gets one too");

        // 6. A 0.5.x choice (a path) -> the id the picker opens at; anything else opens at Download.
        eq(DocIds.idForPath("/storage/emulated/0/Download/WWE 2K14"), "primary:Download/WWE 2K14", "the 0.5.x default");
        eq(DocIds.idForPath("/storage/emulated/10/Download/WWE 2K14/"), "primary:Download/WWE 2K14", "another user, a trailing slash");
        eq(DocIds.idForPath("/sdcard/Games/WWE 2K14"), "primary:Games/WWE 2K14", "/sdcard");
        eq(DocIds.idForPath("/storage/1234-ABCD/Games/WWE 2K14"), "1234-ABCD:Games/WWE 2K14", "a card");
        eq(DocIds.idForPath("/storage/emulated/0"), "primary:", "the storage's root");
        eq(DocIds.idForPath("/storage/self/primary/x"), null, "the self link is not a volume");
        eq(DocIds.idForPath("/storage/emulated/legacy/x"), null, "not a user number");
        eq(DocIds.idForPath("/data/user/0/x"), null, "the app's private folder has no document id");
        eq(DocIds.idForPath("app"), null, "the app choice is not a path");
        eq(DocIds.initialIdFor("/storage/emulated/0/Download/WWE 2K14"), "primary:Download/WWE 2K14", "updaters open at their folder");
        eq(DocIds.initialIdFor(null), "primary:Download", "never chosen: Download");
        eq(DocIds.initialIdFor("app"), "primary:Download", "kept in the app: Download");

        System.out.println(fails == 0 ? "doc_tree: OK (" + checks + " checks)" : "doc_tree: " + fails + " of " + checks + " checks FAILED");
        System.exit(fails == 0 ? 0 : 1);
    }
}
