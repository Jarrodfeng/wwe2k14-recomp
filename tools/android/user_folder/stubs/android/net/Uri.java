// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.net;

public class Uri {
    public String authority, treeId;

    public Uri(String authority, String treeId) { this.authority = authority; this.treeId = treeId; }
    public String getAuthority() { return authority; }
}
