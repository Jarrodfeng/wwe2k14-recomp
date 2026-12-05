// wwe2k14 Android port (S112 FOLDERPICK, docs/research/s112/FOLDERPICK.md). The player's files folder reached through the grant Android's
// folder picker gives (ACTION_OPEN_DOCUMENT_TREE + takePersistableUriPermission) instead of All files access: every file operation the
// native readers need, by a path inside the folder ("mods/titantron/12.bik2"). A file is opened as a real descriptor (detachFd: the native
// side reads / writes / maps it as /proc/self/fd/N, as the picked game file already is: GameActivity.openGameFile, SDK
// mapped_memory_posix.cpp MappedMemory::Open); listing, making folders, deleting and renaming go through DocumentsContract.
// The ids are DocIds.java's (the storage provider's "<volume>:<path>"), so an open costs one provider call, not one per path segment.
// Used by S112 APPFOLDER's one-time copy of a 0.5.x folder (LauncherActivity.treeSource, FolderMigration) and for the game's disc image
// that copy leaves in the old folder (LauncherActivity.folderDone); the player's own files are in the app's folder (UserFolder.java).
package io.github.jarrodfeng.wwe2k14;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.util.Log;

import java.util.ArrayList;
import java.util.List;

final class DocTree {
    private static final String TAG = "wwe2k14";
    /** The phone's own storage provider: its ids are paths (DocIds), the only provider a files folder may live on. */
    static final String AUTHORITY = "com.android.externalstorage.documents";
    static final int MISSING = 0, FILE = 1, DIR = 2;
    private static final String[] COLS = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
            Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED};

    final ContentResolver cr;
    final Uri tree;       // the picked folder's tree (the grant)
    final String rootId;  // the files folder's id inside it (DocIds.filesRootFor)

    DocTree(Context c, Uri tree, String rootId) {
        this.cr = c.getContentResolver();
        this.tree = tree;
        this.rootId = rootId;
    }

    /** The picker's starting place (EXTRA_INITIAL_URI) for an old shared-folder path, else Download (DocIds.initialIdFor). */
    static Uri initialUri(String oldChoicePath) {
        return DocumentsContract.buildDocumentUri(AUTHORITY, DocIds.initialIdFor(oldChoicePath));
    }

    /** Keeps the picker's grant across restarts; false = the provider is not the phone's storage or the grant was refused. */
    static boolean persist(Context c, Uri tree) {
        if (tree == null || !AUTHORITY.equals(tree.getAuthority())) return false;
        try {
            c.getContentResolver().takePersistableUriPermission(tree,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            return true;
        } catch (SecurityException e) {
            Log.w(TAG, "doc tree: grant not kept for " + tree, e);
            return false;
        }
    }

    /** Is the grant on `tree` still held (read and write)? A player can take it back in the system settings. */
    static boolean granted(Context c, Uri tree) {
        if (tree == null) return false;
        for (UriPermission p : c.getContentResolver().getPersistedUriPermissions())
            if (p.getUri().equals(tree) && p.isReadPermission() && p.isWritePermission()) return true;
        return false;
    }

    /** The document address of `rel` (null = refused: DocIds.normalize). */
    Uri uri(String rel) {
        String id = DocIds.childId(rootId, rel);
        return id == null ? null : DocumentsContract.buildDocumentUriUsingTree(tree, id);
    }

    /** {kind (MISSING / FILE / DIR), size, last modified ms}. */
    long[] stat(String rel) {
        Uri u = uri(rel);
        if (u == null) return new long[] {MISSING, 0, 0};
        try (Cursor q = cr.query(u, COLS, null, null, null)) {
            if (q == null || !q.moveToFirst()) return new long[] {MISSING, 0, 0};
            boolean dir = Document.MIME_TYPE_DIR.equals(q.getString(2));
            return new long[] {dir ? DIR : FILE, q.isNull(3) ? 0 : q.getLong(3), q.isNull(4) ? 0 : q.getLong(4)};
        } catch (Exception e) {  // the provider answers a missing document with an exception
            return new long[] {MISSING, 0, 0};
        }
    }

    /** One row per child: "d" or "f", tab, size, tab, last modified ms, tab, name. null = not a folder or not reachable. */
    String[] list(String rel) {
        String id = DocIds.childId(rootId, rel);
        if (id == null) return null;
        Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        List<String> out = new ArrayList<>();
        try (Cursor q = cr.query(kids, COLS, null, null, null)) {
            if (q == null) return null;
            while (q.moveToNext()) {
                boolean dir = Document.MIME_TYPE_DIR.equals(q.getString(2));
                out.add((dir ? "d" : "f") + "\t" + (q.isNull(3) ? 0 : q.getLong(3)) + "\t" + (q.isNull(4) ? 0 : q.getLong(4)) + "\t"
                        + q.getString(1));
            }
        } catch (Exception e) {
            Log.w(TAG, "doc tree: cannot list " + rel, e);
            return null;
        }
        return out.toArray(new String[0]);
    }

    /** Makes rel and every missing folder above it; true = it is a folder now. */
    boolean mkdirs(String rel) {
        String n = DocIds.normalize(rel);
        if (n == null) return false;
        if (n.isEmpty()) return stat("")[0] == DIR;
        long kind = stat(n)[0];
        if (kind == DIR) return true;
        if (kind == FILE) return false;
        String parent = DocIds.parentOf(n);
        if (!mkdirs(parent)) return false;
        try {
            return DocumentsContract.createDocument(cr, uri(parent), Document.MIME_TYPE_DIR, DocIds.nameOf(n)) != null && stat(n)[0] == DIR;
        } catch (Exception e) {
            Log.w(TAG, "doc tree: cannot make " + n, e);
            return false;
        }
    }

    /**
     * The file rel opened: mode "r", "w", "wt", "wa", "rw" or "rwt" (ParcelFileDescriptor's). A write mode makes a missing file (and its
     * folders) first. Returns the descriptor the caller now owns, -1 = cannot.
     */
    int open(String rel, String mode) {
        String n = DocIds.normalize(rel);
        if (n == null || n.isEmpty()) return -1;
        try {
            if (mode.contains("w") && stat(n)[0] == MISSING) {
                String parent = DocIds.parentOf(n);
                // (application/octet-stream: the provider keeps the name as given, no extension added)
                if (!mkdirs(parent) || DocumentsContract.createDocument(cr, uri(parent), "application/octet-stream", DocIds.nameOf(n)) == null)
                    return -1;
                if (stat(n)[0] != FILE) return -1;  // (the provider named it otherwise: never write under a name nobody asked for)
            }
            ParcelFileDescriptor pfd = cr.openFileDescriptor(uri(n), mode);
            return pfd == null ? -1 : pfd.detachFd();
        } catch (Exception e) {
            Log.w(TAG, "doc tree: cannot open " + n + " (" + mode + ")", e);
            return -1;
        }
    }

    /** Deletes rel (a folder with everything in it); true = gone (or was not there). */
    boolean delete(String rel) {
        String n = DocIds.normalize(rel);
        if (n == null || n.isEmpty()) return false;  // never the files folder itself
        if (stat(n)[0] == MISSING) return true;
        try {
            return DocumentsContract.deleteDocument(cr, uri(n));
        } catch (Exception e) {
            Log.w(TAG, "doc tree: cannot delete " + n, e);
            return false;
        }
    }

    /**
     * Renames / moves `from` to `to` inside the folder. A `to` that exists is deleted first (a POSIX rename replaces; here the two steps are
     * not one: a write-then-rename save must still keep its old copy until this returns). true = done.
     */
    boolean rename(String from, String to) {
        String a = DocIds.normalize(from), b = DocIds.normalize(to);
        if (a == null || b == null || a.isEmpty() || b.isEmpty() || a.equals(b)) return a != null && a.equals(b);
        if (stat(a)[0] == MISSING) return false;
        try {
            if (stat(b)[0] != MISSING && !delete(b)) return false;
            String pa = DocIds.parentOf(a), pb = DocIds.parentOf(b);
            Uri moved = uri(a);
            if (!pa.equals(pb)) {
                if (!mkdirs(pb)) return false;
                moved = DocumentsContract.moveDocument(cr, uri(a), uri(pa), uri(pb));
                if (moved == null) return false;
            }
            if (!DocIds.nameOf(a).equals(DocIds.nameOf(b)) && DocumentsContract.renameDocument(cr, moved, DocIds.nameOf(b)) == null)
                return false;
            return stat(b)[0] != MISSING;
        } catch (Exception e) {
            Log.w(TAG, "doc tree: cannot rename " + a + " -> " + b, e);
            return false;
        }
    }
}
