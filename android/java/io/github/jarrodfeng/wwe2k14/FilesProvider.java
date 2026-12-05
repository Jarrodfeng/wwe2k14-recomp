// wwe2k14 Android port (S112 APPFOLDER, docs/research/s112/APPFOLDER.md; Jarrod 2026-12-05, design B). The player's files (UserFolder.java:
// the app's own folder) published as a "WWE 2K14" place in Android's Files app and in every system file picker, so saves and mods are
// reached with no file manager permission: read, write, make files and folders, delete, rename. Its top shows the six folders under the
// names a 0.5.x shared folder gave them (saves, mods, dlc, game, screenshots, logos; "kept before 0.5.3" when FolderMigration kept
// anything aside); the app's working files (settings, logs, caches) and the save folder's shader cache are never shown.
// Document ids: UserFolder.DOC_TOP, else "<shown name>[/<path inside it>]" (UserFolder.fileFor: nothing outside those folders is named).
// Runs in its own process (":files", AndroidManifest.xml), so the launcher's start (which ends its process when a game runs) never stops an
// open Files app; every process of the app reads the same folder (getExternalFilesDir).
package io.github.jarrodfeng.wwe2k14;

import android.database.Cursor;
import android.database.MatrixCursor;
import android.os.CancellationSignal;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.provider.DocumentsContract.Root;
import android.provider.DocumentsProvider;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.Locale;

public final class FilesProvider extends DocumentsProvider {
    static final String AUTHORITY = "io.github.jarrodfeng.wwe2k14.documents";
    private static final String ROOT_ID = "wwe2k14";
    private static final String[] ROOT_COLS = {Root.COLUMN_ROOT_ID, Root.COLUMN_FLAGS, Root.COLUMN_TITLE, Root.COLUMN_SUMMARY,
            Root.COLUMN_DOCUMENT_ID, Root.COLUMN_ICON, Root.COLUMN_AVAILABLE_BYTES};
    private static final String[] DOC_COLS = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
            Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED, Document.COLUMN_FLAGS};

    @Override
    public boolean onCreate() { return true; }

    private File app() { return UserFolder.appDir(getContext()); }

    @Override
    public Cursor queryRoots(String[] projection) {
        MatrixCursor c = new MatrixCursor(projection != null ? projection : ROOT_COLS);
        MatrixCursor.RowBuilder r = c.newRow();
        r.add(Root.COLUMN_ROOT_ID, ROOT_ID);
        r.add(Root.COLUMN_FLAGS, Root.FLAG_SUPPORTS_CREATE | Root.FLAG_SUPPORTS_IS_CHILD | Root.FLAG_LOCAL_ONLY);
        r.add(Root.COLUMN_TITLE, "WWE 2K14");
        r.add(Root.COLUMN_SUMMARY, "Saves, mods, DLC, game, screenshots");
        r.add(Root.COLUMN_DOCUMENT_ID, UserFolder.DOC_TOP);
        r.add(Root.COLUMN_ICON, getContext().getApplicationInfo().icon);
        r.add(Root.COLUMN_AVAILABLE_BYTES, app().getUsableSpace());
        return c;
    }

    @Override
    public Cursor queryDocument(String documentId, String[] projection) throws FileNotFoundException {
        MatrixCursor c = new MatrixCursor(projection != null ? projection : DOC_COLS);
        if (UserFolder.DOC_TOP.equals(documentId)) row(c, documentId, null, "WWE 2K14");
        else {
            File f = resolve(documentId);
            if (!f.exists()) throw new FileNotFoundException(documentId);
            row(c, documentId, f, nameOf(documentId));
        }
        return c;
    }

    @Override
    public Cursor queryChildDocuments(String parentId, String[] projection, String sortOrder) throws FileNotFoundException {
        MatrixCursor c = new MatrixCursor(projection != null ? projection : DOC_COLS);
        File app = app();
        if (UserFolder.DOC_TOP.equals(parentId)) {
            for (String[] it : UserFolder.ITEMS) {
                File d = UserFolder.shownDir(app, it[1]);
                if (!d.isDirectory()) d.mkdirs();  // (each of the six is always there to drop files into)
                row(c, it[1], d, it[1]);
            }
            File kept = UserFolder.shownDir(app, UserFolder.KEPT[1]);
            if (kept.isDirectory()) row(c, UserFolder.KEPT[1], kept, UserFolder.KEPT[1]);
        } else {
            File dir = resolve(parentId);
            File[] kids = dir.listFiles();
            String shown = shownOf(parentId), inside = insideOf(parentId);
            if (kids != null)
                for (File k : kids) {
                    String rel = inside.isEmpty() ? k.getName() : inside + "/" + k.getName();
                    if (UserFolder.hidden(shown, rel)) continue;
                    row(c, parentId + "/" + k.getName(), k, k.getName());
                }
        }
        c.setNotificationUri(getContext().getContentResolver(), DocumentsContract.buildChildDocumentsUri(AUTHORITY, parentId));
        return c;
    }

    @Override
    public ParcelFileDescriptor openDocument(String documentId, String mode, CancellationSignal signal) throws FileNotFoundException {
        File f = resolve(documentId);
        if (f.isDirectory()) throw new FileNotFoundException(documentId + " is a folder");
        return ParcelFileDescriptor.open(f, ParcelFileDescriptor.parseMode(mode));
    }

    @Override
    public String createDocument(String parentId, String mimeType, String displayName) throws FileNotFoundException {
        if (UserFolder.DOC_TOP.equals(parentId)) throw new UnsupportedOperationException("make it inside one of the folders");
        File dir = resolve(parentId);
        if (!dir.isDirectory() && !dir.mkdirs()) throw new FileNotFoundException("cannot make " + parentId);
        String name = clean(displayName);
        File f = new File(dir, name);
        for (int n = 1; f.exists(); n++) {
            int dot = Document.MIME_TYPE_DIR.equals(mimeType) ? -1 : name.lastIndexOf('.');
            f = new File(dir, dot > 0 ? name.substring(0, dot) + " (" + n + ")" + name.substring(dot) : name + " (" + n + ")");
        }
        try {
            boolean made = Document.MIME_TYPE_DIR.equals(mimeType) ? f.mkdir() : f.createNewFile();
            if (!made) throw new FileNotFoundException("cannot make " + f.getName());
        } catch (IOException e) {
            throw new FileNotFoundException("cannot make " + f.getName() + ": " + e.getMessage());
        }
        changed(parentId);
        return parentId + "/" + f.getName();
    }

    @Override
    public void deleteDocument(String documentId) throws FileNotFoundException {
        if (documentId.indexOf('/') < 0) throw new UnsupportedOperationException("the WWE 2K14 folders themselves stay");
        File f = resolve(documentId);
        FolderMigration.deleteTree(f);
        if (f.exists()) throw new FileNotFoundException("cannot delete " + documentId);
        changed(parentOf(documentId));
    }

    @Override
    public String renameDocument(String documentId, String displayName) throws FileNotFoundException {
        if (documentId.indexOf('/') < 0) throw new UnsupportedOperationException("the WWE 2K14 folders keep their names");
        File f = resolve(documentId);
        String name = clean(displayName), parent = parentOf(documentId);
        if (name.equals(f.getName())) return null;
        File to = new File(f.getParentFile(), name);
        if (to.exists()) throw new IllegalStateException(name + " is already there");
        if (!f.renameTo(to)) throw new FileNotFoundException("cannot rename " + documentId);
        changed(parent);
        return parent + "/" + name;
    }

    @Override
    public boolean isChildDocument(String parentId, String documentId) {
        if (UserFolder.DOC_TOP.equals(parentId)) return !UserFolder.DOC_TOP.equals(documentId);
        return documentId.startsWith(parentId + "/");
    }

    @Override
    public String getDocumentType(String documentId) throws FileNotFoundException {
        if (UserFolder.DOC_TOP.equals(documentId)) return Document.MIME_TYPE_DIR;
        File f = resolve(documentId);
        return f.isDirectory() ? Document.MIME_TYPE_DIR : mimeOf(f.getName());
    }

    // ------------------------------------------------------------------

    // The file an id names, inside its shown folder even through a link (UserFolder.fileFor refuses every other id).
    private File resolve(String documentId) throws FileNotFoundException {
        File app = app();
        File f = UserFolder.fileFor(app, documentId);
        if (f == null) throw new FileNotFoundException(documentId);
        try {
            String base = UserFolder.shownDir(app, shownOf(documentId)).getCanonicalPath(), p = f.getCanonicalPath();
            if (!p.equals(base) && !p.startsWith(base + File.separator)) throw new FileNotFoundException(documentId);
        } catch (IOException e) {
            throw new FileNotFoundException(documentId);
        }
        return f;
    }

    private void row(MatrixCursor c, String id, File f, String name) {
        boolean dir = f == null || f.isDirectory();
        boolean top = f == null || id.indexOf('/') < 0;  // the top and the six folders: no delete, no rename
        int flags = 0;
        if (dir && f != null) flags |= Document.FLAG_DIR_SUPPORTS_CREATE;
        if (!dir) flags |= Document.FLAG_SUPPORTS_WRITE;
        if (!top) flags |= Document.FLAG_SUPPORTS_DELETE | Document.FLAG_SUPPORTS_RENAME;
        MatrixCursor.RowBuilder r = c.newRow();
        r.add(Document.COLUMN_DOCUMENT_ID, id);
        r.add(Document.COLUMN_DISPLAY_NAME, name);
        r.add(Document.COLUMN_MIME_TYPE, dir ? Document.MIME_TYPE_DIR : mimeOf(name));
        r.add(Document.COLUMN_SIZE, dir ? null : f.length());
        r.add(Document.COLUMN_LAST_MODIFIED, f == null ? null : f.lastModified());
        r.add(Document.COLUMN_FLAGS, flags);
    }

    private void changed(String parentId) {
        getContext().getContentResolver().notifyChange(DocumentsContract.buildChildDocumentsUri(AUTHORITY, parentId), null, 0);
    }

    private static String shownOf(String id) { int s = id.indexOf('/'); return s < 0 ? id : id.substring(0, s); }
    private static String insideOf(String id) { int s = id.indexOf('/'); return s < 0 ? "" : id.substring(s + 1); }
    private static String nameOf(String id) { return id.substring(id.lastIndexOf('/') + 1); }
    private static String parentOf(String id) { int s = id.lastIndexOf('/'); return s < 0 ? UserFolder.DOC_TOP : id.substring(0, s); }

    // A name as one path segment: no separator, no NUL, never "." or "..".
    private static String clean(String name) {
        String n = name == null ? "" : name.replace('/', '_').replace('\\', '_').replace('\0', '_').trim();
        return n.isEmpty() || n.equals(".") || n.equals("..") ? "file" : n;
    }

    private static String mimeOf(String name) {
        int dot = name.lastIndexOf('.');
        String t = dot < 0 ? null : MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substring(dot + 1).toLowerCase(Locale.ROOT));
        return t != null ? t : "application/octet-stream";
    }
}
