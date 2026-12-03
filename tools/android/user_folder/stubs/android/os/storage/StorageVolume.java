// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.os.storage;

import java.io.File;

public class StorageVolume {
    public final String uuid;
    public final File dir;

    public StorageVolume(String uuid, File dir) { this.uuid = uuid; this.dir = dir; }
    public String getUuid() { return uuid; }
    public File getDirectory() { return dir; }
}
