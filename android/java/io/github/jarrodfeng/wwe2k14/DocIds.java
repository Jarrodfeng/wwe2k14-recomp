// wwe2k14 Android port (S112 FOLDERPICK, docs/research/s112/FOLDERPICK.md; Jarrod 2026-12-05: "drop all files access ... we can just have
// players chose now instead"). The string rules of the player's files folder reached through Android's folder picker (Storage Access
// Framework) instead of All files access: a path inside the folder -> the document id the phone's storage provider
// (com.android.externalstorage.documents) gives it, and an old shared-folder path (0.5.x, user_folder.txt) -> the id the picker opens at.
// Pure Java, no android.* (host-tested: tools/android/doc_tree.ps1). The calls that use them: DocTree.java.
//
// The provider's document ids are "<volume>:<path inside the volume>" ("primary:Download/WWE 2K14/mods/x.mp4"), so a file's id is the
// folder's id + "/" + its path inside the folder: no listing per path segment.
package io.github.jarrodfeng.wwe2k14;

final class DocIds {
    /** The files folder's own name (UserFolder.java ROOT_NAME): a picked folder gets one inside it unless it already is one. */
    static final String ROOT_NAME = "WWE 2K14";

    private DocIds() {}

    /**
     * A path inside the files folder in one form: '/'-separated, no empty or "." segment, "" = the folder itself. null = refused (a ".."
     * segment, a backslash, a NUL: nothing outside the folder is ever named).
     */
    static String normalize(String rel) {
        if (rel == null || rel.indexOf('\\') >= 0 || rel.indexOf('\0') >= 0) return null;
        StringBuilder out = new StringBuilder();
        for (String seg : rel.split("/", -1)) {
            if (seg.isEmpty() || seg.equals(".")) continue;
            if (seg.equals("..")) return null;
            if (out.length() > 0) out.append('/');
            out.append(seg);
        }
        return out.toString();
    }

    /** The document id of `rel` inside the folder whose id is rootId ("primary:" = a volume's own root). null = refused. */
    static String childId(String rootId, String rel) {
        String n = normalize(rel);
        if (rootId == null || rootId.indexOf(':') < 0 || n == null) return null;
        if (n.isEmpty()) return rootId;
        return rootId.endsWith(":") ? rootId + n : rootId + "/" + n;
    }

    /** The path inside the folder rootId of the document docId: "" = the folder itself, null = not inside it. */
    static String relOf(String rootId, String docId) {
        if (rootId == null || docId == null) return null;
        if (docId.equals(rootId)) return "";
        String prefix = rootId.endsWith(":") ? rootId : rootId + "/";
        if (!docId.startsWith(prefix)) return null;
        String n = normalize(docId.substring(prefix.length()));
        return n == null || n.isEmpty() ? null : n;
    }

    /** The parent's path of rel ("" for a top-level name); null for the folder itself or a refused rel. */
    static String parentOf(String rel) {
        String n = normalize(rel);
        if (n == null || n.isEmpty()) return null;
        int slash = n.lastIndexOf('/');
        return slash < 0 ? "" : n.substring(0, slash);
    }

    /** The last name of rel; null for the folder itself or a refused rel. */
    static String nameOf(String rel) {
        String n = normalize(rel);
        if (n == null || n.isEmpty()) return null;
        return n.substring(n.lastIndexOf('/') + 1);
    }

    /**
     * The files folder for a folder the player picked (as UserFolder.rootFor): the picked folder itself when it already is one of ours
     * (holds the marker, as a 0.5.x Download/WWE 2K14 does), else a WWE 2K14 folder inside it.
     */
    static String filesRootFor(String pickedId, boolean pickedHoldsMarker) {
        if (pickedId == null || pickedId.indexOf(':') < 0) return null;
        return pickedHoldsMarker ? pickedId : childId(pickedId, ROOT_NAME);
    }

    /**
     * The document id of a path on the phone's shared storage (a 0.5.x user_folder.txt choice such as /storage/emulated/0/Download/WWE 2K14):
     * /storage/emulated/N and /sdcard -> "primary:", /storage/XXXX-XXXX (a card) -> "XXXX-XXXX:". null = not on shared storage.
     */
    static String idForPath(String path) {
        if (path == null || !path.startsWith("/")) return null;
        String p = path;
        while (p.length() > 1 && p.endsWith("/")) p = p.substring(0, p.length() - 1);
        String vol, rest;
        if (p.equals("/sdcard") || p.startsWith("/sdcard/")) {
            vol = "primary";
            rest = p.substring("/sdcard".length());
        } else if (p.startsWith("/storage/emulated/")) {
            String after = p.substring("/storage/emulated/".length());
            int slash = after.indexOf('/');
            String user = slash < 0 ? after : after.substring(0, slash);
            if (user.isEmpty() || !user.chars().allMatch(Character::isDigit)) return null;
            vol = "primary";
            rest = slash < 0 ? "" : after.substring(slash);
        } else if (p.startsWith("/storage/")) {
            String after = p.substring("/storage/".length());
            int slash = after.indexOf('/');
            vol = slash < 0 ? after : after.substring(0, slash);
            if (vol.isEmpty() || vol.equals("self") || vol.equals("emulated")) return null;
            rest = slash < 0 ? "" : after.substring(slash);
        } else {
            return null;
        }
        String n = normalize(rest);
        return n == null ? null : vol + ":" + n;
    }

    /**
     * Where the picker opens: inside the old shared folder (0.5.x: Download/WWE 2K14, which holds the marker, so "use this folder" keeps it
     * as it is: one tap), else Download (a new WWE 2K14 folder is made inside whatever the player picks).
     */
    static String initialIdFor(String oldChoicePath) {
        String id = idForPath(oldChoicePath);
        return id != null ? id : "primary:Download";
    }
}
