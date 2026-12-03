// S113 ANDSTORE review: host stub (tools/android/user_folder.ps1); see android/content/Context.java.
package android.util;

public class Log {
    public static int i(String tag, String msg) { System.out.println("  [log i] " + msg); return 0; }
    public static int w(String tag, String msg) { System.out.println("  [log w] " + msg); return 0; }
    public static int w(String tag, String msg, Throwable t) { System.out.println("  [log w] " + msg + ": " + t); return 0; }
}
