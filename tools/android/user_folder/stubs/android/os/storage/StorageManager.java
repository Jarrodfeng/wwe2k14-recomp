// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.os.storage;

import java.util.ArrayList;
import java.util.List;

public class StorageManager {
    public final List<StorageVolume> volumes = new ArrayList<>();

    public List<StorageVolume> getStorageVolumes() { return volumes; }
}
