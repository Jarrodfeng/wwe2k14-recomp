// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.provider;

import android.net.Uri;

public class DocumentsContract {
    public static String getTreeDocumentId(Uri tree) { return tree.treeId; }
}
