// S113 ANDSTORE review: the few android.* members UserFolder.java uses, so its move runs on the PC (tools/android/user_folder.ps1).
// Host stubs only: never in the APK (build_apk.ps1 compiles android/java against the real android.jar).
package android.content;

import java.io.File;

public class Context {
    public File externalFilesDir, filesDir;
    public int permission = -1;  // PackageManager.PERMISSION_GRANTED = 0
    public Object storageManager;

    public File getExternalFilesDir(String type) { return externalFilesDir; }
    public File getFilesDir() { return filesDir; }
    public int checkSelfPermission(String permission) { return this.permission; }
    public <T> T getSystemService(Class<T> c) { return c.cast(storageManager); }
}
