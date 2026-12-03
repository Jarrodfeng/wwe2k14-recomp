// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.os;

import java.io.File;

public class Environment {
    public static String DIRECTORY_DOWNLOADS = "Download", DIRECTORY_DOCUMENTS = "Documents";
    public static File storage = new File(".");
    public static boolean manager = true;

    public static boolean isExternalStorageManager() { return manager; }
    public static File getExternalStorageDirectory() { return storage; }
    public static File getExternalStoragePublicDirectory(String type) { return new File(storage, type); }
}
