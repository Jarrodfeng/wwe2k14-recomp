// wwe2k14 Android port (Session 71, ANDROID_PLAN F3 / F4 / F7): the launcher's activity, the app's entry point. The
// launcher itself is native (src/launcher_mobile, liblauncher.so: Dear ImGui on SDL, the PC launcher's look); this class
// does what only Android can: the file pickers (the game file, DLC, save import / export), the share sheet, the
// update check's web request, and starting the game. The native side calls the j* methods on SDL's thread and gets
// answers through nativeEvent (kinds = mobile_platform.h Event::Kind).
//
// The game runs in its own process (GameActivity, android:process=":game"): PLAY starts it and closes the launcher, so
// each game starts fresh and the launcher's memory is free for it.
package io.github.jarrodfeng.wwe2k14;

import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.text.InputType;
import android.util.Log;
import android.webkit.MimeTypeMap;
import android.widget.EditText;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

import org.libsdl.app.SDLActivity;

public class LauncherActivity extends SDLActivity {
    private static final String TAG = "wwe2k14";
    // mobile_platform.h Event::Kind
    static final int EV_GAME_PICKED = 0, EV_DLC_ADDED = 1, EV_SAVES_EXPORTED = 2, EV_SAVES_IMPORTED = 3, EV_UPDATE = 4,
            EV_BACK = 5, EV_MESSAGE = 6, EV_DRIVER_IMPORTED = 7, EV_UPDATE_PROGRESS = 8, EV_UPDATE_DOWNLOADED = 9;
    private static final int REQ_GAME = 7101, REQ_DLC = 7102, REQ_EXPORT = 7103, REQ_IMPORT = 7104, REQ_DRIVER = 7105;
    // Session 98 (IMPORT TRON PREVIEWS): the PC launcher's EXPORT FOR PHONE zip; the native side reads it in place (jOpenFd)
    static final int EV_TRONZIP_PICKED = 10;
    private static final int REQ_TRONZIP = 7106;
    // Lane 286 (custom music on the phone): songs picked into a folder (EV_SONGS_ADDED: a = what happened, b = the theme stem, "" = new
    // songs) and a text typed in a dialog (EV_TEXT: a = the text, b = the tag the native side gave; ok = false: cancelled).
    static final int EV_SONGS_ADDED = 11, EV_TEXT = 12;
    private static final int REQ_SONGS = 7107;
    // S113 ANDSTORE / S112 APPFOLDER: the player's own files (UserFolder.java: the app's own folder) and the one-time copy of a 0.5.x shared
    // folder (FolderMigration.java). EV_USER_FOLDER ends a copy or a skip (ok = done, a = what happened, "" = cancelled); REQ_FOLDER = the
    // folder picker whose grant reads the old folder.
    static final int EV_USER_FOLDER = 13;
    private static final int REQ_FOLDER = 7108;
    // S113 ANDLOGO: pictures picked for MODS > LOGOS, copied into the launcher's staging folder (EV_LOGOS_PICKED: a = what happened; ok = at
    // least one). = mobile_platform.h Event::kLogosPicked (tools\tests\logo_phone_test.cpp checks the number).
    static final int EV_LOGOS_PICKED = 14;
    private static final int REQ_LOGOS = 7110;
    // S114 TRONSPHONE: one video picked for MODS > TRONS, copied into the launcher's staging folder (EV_VIDEO_PICKED: ok = copied, a = the
    // copy's file name or why not, b = the purpose the launcher gave). = mobile_platform.h Event::kVideoPicked.
    static final int EV_VIDEO_PICKED = 15;
    private static final int REQ_VIDEO = 7111;
    private static final String[] VIDEO_EXTS = {".mp4", ".mov", ".mkv", ".bik2"};  // the files the game plays as a tron (src\tron_slots_core.h kTronExts)
    private String pendingLogoDir;  // the staging folder of the picture picker that is open
    private long moveSaidAt;       // when the last progress line of the copy was sent (the copy's thread only)
    // S113 ANDSTORE review: copies into the player's folder still running (ADD DLC, songs, IMPORT SAVE: each on its own thread, into a
    // folder the native side named before). The copy of a 0.5.x folder waits for them (startMigration); the native side keeps those buttons
    // off while it is due.
    // A guard: the structural form is one writer lane for the player's folder that resolves the folder when it runs.
    private static final java.util.concurrent.atomic.AtomicInteger copiesRunning = new java.util.concurrent.atomic.AtomicInteger();
    private static final String[] SONG_EXTS = {".mp3", ".m4a", ".wav", ".flac", ".wma", ".aac", ".ogg", ".opus", ".oga", ".mp4"};  // = audio_import::kExts
    // What the audio picker is for (lane 297): "@library" / "@new" = several files, each keeps its name; digits = one file saved as <id>.<ext> (a wrestler's theme).
    // The whole value travels back in the answer (EV_SONGS_ADDED's b), so the launcher knows the purpose even if it was recreated meanwhile.
    private String pendingStem = "";

    static native void nativeEvent(int kind, boolean ok, String a, String b);

    private String pendingDir;  // the DLC / save folder of the picker that is open
    private boolean startingGame;
    private OnBackInvokedCallback backCallback;

    @Override
    protected String[] getLibraries() {
        return new String[] {"c++_shared", "launcher"};
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Session 95: the icon tapped while a game runs brings that game forward; a second launcher here would only start a second
        // game over it. The process ends here, so SDL's onCreate never runs.
        // Session 98: except while BUILD TRON PREVIEWS is past the game's boot (it needs no screen then: TronExportService): the
        // launcher opens over it and shows the progress (mobile_main.cpp TronsPoll). During the boot the game comes forward as before.
        if (!getIntent().getBooleanExtra(GameActivity.EXTRA_FROM_GAME, false) && gameProcessAlive() && !tronExportPastBoot()) {
            Log.i(TAG, "the game is running: bringing it forward");
            startActivity(new Intent(this, GameActivity.class).putExtra(GameActivity.EXTRA_BRING_BACK, true));
            finish();
            overridePendingTransition(0, 0);
            android.os.Process.killProcess(android.os.Process.myPid());
            return;
        }
        writeLastGameExit();  // Session 73: before the native launcher starts (it reads the file at its start)
        writeLastLauncherExit();  // Session 95 (LADDER): the launcher's own process
        if (savedInstanceState != null) {  // Session 95 (LADDER)
            pendingDir = savedInstanceState.getString("pendingDir");
            String st = savedInstanceState.getString("pendingStem");
            if (st != null) pendingStem = st;
        }
        super.onCreate(savedInstanceState);
        HighRefresh.ask(this, "launcher");  // S112 SCROLLFEEL: the screen's fastest mode for the launcher window (OPPO holds 60 otherwise)
        // Back = the launcher's own page back (the main page leaves the app). Android 13+ with predictive back
        // (the manifest opts in) sends it here; older versions send the Back key to SDL, which the native side reads.
        if (Build.VERSION.SDK_INT >= 33) {
            backCallback = () -> event(EV_BACK, true, null, null);
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, backCallback);
        }
        // S112 APPFOLDER: a copy of the 0.5.x folder that committed just before an app kill left its staging folder and journal: gone now.
        if (UserFolder.oldShared(this) == null) FolderMigration.tidy(UserFolder.appDir(this));
    }

    // Session 95 (LADDER): the folder a picker is for (DLC, saves, drivers) is kept when Android recreates this activity while the
    // picker is open (rotation, memory pressure); it used to come back null and the copy crashed or went nowhere.
    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        if (pendingDir != null) out.putString("pendingDir", pendingDir);
        out.putString("pendingStem", pendingStem);
    }

    @Override
    protected void onDestroy() {
        if (Build.VERSION.SDK_INT >= 33 && backCallback != null)
            getOnBackInvokedDispatcher().unregisterOnBackInvokedCallback(backCallback);
        super.onDestroy();
        // A fresh process for the next launcher start (SDL's state is per process). The game, if starting, has its own.
        if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid());
    }

    // Session 95 (LADDER): how Android ended the launcher's own process the last time (writeLastGameExit reads only ":game"). A launcher
    // that died of a crash or low memory left nothing behind. logs/last_launcher_exit.txt goes into the shared zip.
    private void writeLastLauncherExit() {
        if (Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = getSystemService(ActivityManager.class);
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(getPackageName(), 0, 8);
            for (ApplicationExitInfo e : exits) {
                if (e.getProcessName() == null || !e.getProcessName().equals(getPackageName())) continue;
                int r = e.getReason();
                // (a normal end is the launcher killing its own process after a PLAY: EXIT_SELF / SIGNALED 9 / USER_REQUESTED: not recorded)
                boolean bad = r == ApplicationExitInfo.REASON_CRASH || r == ApplicationExitInfo.REASON_CRASH_NATIVE
                        || r == ApplicationExitInfo.REASON_LOW_MEMORY || r == ApplicationExitInfo.REASON_ANR
                        || r == ApplicationExitInfo.REASON_INITIALIZATION_FAILURE;
                if (!bad) return;
                File logs = new File(filesDir(), "logs");
                if (!logs.isDirectory() && !logs.mkdirs()) return;
                String text = "time: " + new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date(e.getTimestamp()))
                        + "\nreason_code: " + r + "\nstatus: " + e.getStatus() + "\ndescription: " + e.getDescription()
                        + "\nimportance: " + e.getImportance() + "\n";
                try (OutputStream out = new FileOutputStream(new File(logs, "last_launcher_exit.txt"))) {
                    out.write(text.getBytes(StandardCharsets.UTF_8));
                }
                return;
            }
        } catch (Exception e) {
            Log.w(TAG, "could not read the launcher's last exit", e);
        }
    }

    private boolean gameProcessAlive() { return processAlive(":game"); }

    // Is this app's process with that name ending (":game", ":viewer") alive.
    private boolean processAlive(String suffix) {
        ActivityManager am = getSystemService(ActivityManager.class);
        List<ActivityManager.RunningAppProcessInfo> running = am != null ? am.getRunningAppProcesses() : null;
        if (running == null) return false;
        for (ActivityManager.RunningAppProcessInfo p : running)
            if (p.processName != null && p.processName.endsWith(suffix)) return true;
        return false;
    }

    // Session 98: the launcher's marker of a running tron export (mobile_main.cpp TronsPendingPath) and the export's own progress
    // past the boot (src/tron_export.h writes "running" once it has started decoding).
    private boolean tronExportPastBoot() {
        File files = filesDir();
        if (!new File(files, "trons_pending.txt").isFile()) return false;
        TronExportService.Progress p = TronExportService.Progress.read(new File(files, "trons").getAbsolutePath());
        return p != null && (p.exporting() || p.finished());
    }

    /** Session 98: is the game's process (":game") alive (the launcher's view of a running tron export). */
    public boolean jGameAlive() { return gameProcessAlive(); }

    /** Session 98 (review): STOP on a stuck tron export - ends the game's process (same app, same user: allowed). */
    public void jKillGame() {
        ActivityManager am = getSystemService(ActivityManager.class);
        List<ActivityManager.RunningAppProcessInfo> running = am != null ? am.getRunningAppProcesses() : null;
        if (running == null) return;
        for (ActivityManager.RunningAppProcessInfo p : running)
            if (p.processName != null && p.processName.endsWith(":game")) {
                Log.i(TAG, "launcher: stopping the game's process " + p.pid + " (a stuck tron export)");
                android.os.Process.killProcess(p.pid);
            }
    }

    private static void event(int kind, boolean ok, String a, String b) {
        try {
            nativeEvent(kind, ok, a, b);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "launcher: native side not loaded", e);
        }
    }

    // Session 73: how Android says the last game process (":game") ended - a native crash, a low-memory kill, not
    // responding, killed... (ApplicationExitInfo, Android 11+) - into logs/last_game_exit.txt for the native launcher
    // (phone_check.h LastRun) and the shared logs; a native crash's tombstone / an ANR's traces as
    // logs/last_game_exit_trace.bin. Each exit written once (its time kept in logs/last_game_exit.seen).
    private void writeLastGameExit() {
        if (Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = getSystemService(ActivityManager.class);
            List<ApplicationExitInfo> exits = am.getHistoricalProcessExitReasons(getPackageName(), 0, 8);
            ApplicationExitInfo game = null;
            java.util.Set<String> rebuilt = new java.util.HashSet<>();
            try {
                File rp = new File(new File(filesDir(), "logs"), "rebuilt_pid.txt");
                if (rp.isFile())
                    for (String line : new String(java.nio.file.Files.readAllBytes(rp.toPath()), StandardCharsets.UTF_8).split("\\s+"))
                        if (!line.isEmpty()) rebuilt.add(line);
            } catch (Exception ignored) {
            }
            for (ApplicationExitInfo e : exits) {
                if (rebuilt.contains(Integer.toString(e.getPid()))) continue;  // the launcher-bound self-kill of a rebuilt activity
                if (e.getProcessName() != null && e.getProcessName().endsWith(":game")) {
                    game = e;
                    break;
                }
            }
            if (game == null) return;
            File logs = new File(filesDir(), "logs");
            if (!logs.isDirectory() && !logs.mkdirs()) return;
            File seen = new File(logs, "last_game_exit.seen");
            String stamp = Long.toString(game.getTimestamp());
            if (seen.isFile() && stamp.equals(new String(java.nio.file.Files.readAllBytes(seen.toPath()),
                    StandardCharsets.UTF_8).trim())) {
                return;
            }
            String[] reasons = {"UNKNOWN", "EXIT_SELF", "SIGNALED", "LOW_MEMORY", "CRASH", "CRASH_NATIVE", "ANR",
                    "INITIALIZATION_FAILURE", "PERMISSION_CHANGE", "EXCESSIVE_RESOURCE_USAGE", "USER_REQUESTED",
                    "USER_STOPPED", "DEPENDENCY_DIED", "OTHER", "FREEZER", "PACKAGE_STATE_CHANGE", "PACKAGE_UPDATED"};
            int r = game.getReason();
            String text = "time: " + new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date(game.getTimestamp()))
                    + "\nreason: " + (r >= 0 && r < reasons.length ? reasons[r] : "REASON_" + r)
                    + "\nstatus: " + game.getStatus()
                    + "\ndescription: " + game.getDescription()
                    + "\nimportance: " + game.getImportance()
                    + "\npss_kb: " + game.getPss() + "\nrss_kb: " + game.getRss() + "\n";
            try (OutputStream out = new FileOutputStream(new File(logs, "last_game_exit.txt"))) {
                out.write(text.getBytes(StandardCharsets.UTF_8));
            }
            File trace = new File(logs, "last_game_exit_trace.bin");
            if (trace.isFile() && !trace.delete()) Log.w(TAG, "could not delete " + trace);
            try (InputStream in = game.getTraceInputStream()) {
                if (in != null) {
                    try (OutputStream out = new FileOutputStream(trace)) {
                        byte[] buffer = new byte[65536];
                        int n;
                        while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
                    }
                }
            }
            try (OutputStream out = new FileOutputStream(seen)) {
                out.write(stamp.getBytes(StandardCharsets.UTF_8));
            }
            Log.i(TAG, "last game exit: " + text.replace("\n", "; "));
        } catch (Exception e) {
            Log.w(TAG, "could not read the last game exit", e);
        }
    }

    private File filesDir() {
        File f = getExternalFilesDir(null);
        return f != null ? f : getFilesDir();
    }

    // ------------------------------------------------------------------ called by the native launcher

    public String jFilesDir() { return filesDir().getAbsolutePath(); }

    // Session 72 part 8: the player's own drivers, in internal storage (DriverImport: external storage is noexec).
    public String jDriversDir() { return new File(getFilesDir(), "drivers").getAbsolutePath(); }

    public void jImportDriver(String dir) {
        runOnUiThread(() -> {
            pendingDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(i, REQ_DRIVER);
        });
    }

    public int[] jScreenSize() {
        android.graphics.Rect r = Build.VERSION.SDK_INT >= 30 ? getWindowManager().getMaximumWindowMetrics().getBounds() : null;
        if (r != null) return new int[] {r.width(), r.height()};
        android.util.DisplayMetrics m = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(m);
        return new int[] {m.widthPixels, m.heightPixels};
    }

    public void jPickGame() {
        runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            startActivityForResult(i, REQ_GAME);
        });
    }

    /** The picked game file opened for reading; the caller owns the descriptor. -1 when it can't be opened. */
    public int jOpenFd(String uri) {
        try {
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(Uri.parse(uri), "r");
            if (pfd == null) return -1;
            // Session 95 (LADDER): the game reads the file in place by position. A provider that streams (some cloud folders) gives a
            // descriptor that cannot seek: say so now instead of failing later with a half-read disc.
            try {
                android.system.Os.lseek(pfd.getFileDescriptor(), 0, android.system.OsConstants.SEEK_END);
                android.system.Os.lseek(pfd.getFileDescriptor(), 0, android.system.OsConstants.SEEK_SET);
            } catch (android.system.ErrnoException e) {
                Log.w(TAG, "launcher: " + uri + " cannot seek (" + e.getMessage() + "): not usable in place");
                pfd.close();
                return -2;
            }
            return pfd.detachFd();
        } catch (Exception e) {
            Log.w(TAG, "launcher: cannot open " + uri, e);
            return -1;
        }
    }

    public void jAddDlc(String dir) {
        runOnUiThread(() -> {
            pendingDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, REQ_DLC);
        });
    }

    /**
     * Lane 286: pick songs (the MUSIC group of the MODS page). stem "" = several files, each keeps its name (NEW SONGS); a stem such as
     * "343" = one file, saved as 343.<its extension> (a wrestler's theme). The copy goes to dir; the answer is EV_SONGS_ADDED.
     */
    public void jPickAudio(String dir, String stem) {
        runOnUiThread(() -> {
            pendingDir = dir;
            pendingStem = stem == null ? "" : stem;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"audio/*", "application/ogg", "application/octet-stream"})
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, pendingStem.isEmpty() || pendingStem.startsWith("@"));
            startActivityForResult(i, REQ_SONGS);
        });
    }

    /**
     * S113 ANDLOGO: pick pictures for LOGOS (the MODS page), several at once. Each is copied into dir twice (copyLogos): its own bytes as
     * pick<ms>_<kk>.orig.<ext> (kept later in the player's folder as 2K14_LOGO<N>.<ext>) and, decoded by Android, as pick<ms>_<kk>.png, the
     * picture the launcher writes into the save (src\launcher\logo_write.h). The answer is EV_LOGOS_PICKED.
     */
    public void jPickLogos(String dir) {
        runOnUiThread(() -> {
            pendingLogoDir = dir;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("image/*")
                    .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, REQ_LOGOS);
        });
    }

    /**
     * S114 TRONSPHONE: pick one video for MODS > TRONS (a superstar's tron, a new custom tron). It is copied into dir under its own name
     * (the launcher then moves it into the mods folder's titantron folder); the answer is EV_VIDEO_PICKED. purpose is the launcher's tag,
     * carried back unchanged (kept in pendingStem, which survives a rebuilt activity).
     */
    public void jPickVideo(String dir, String purpose) {
        runOnUiThread(() -> {
            pendingDir = dir;
            pendingStem = purpose == null ? "" : purpose;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"video/*", "application/octet-stream"});
            startActivityForResult(i, REQ_VIDEO);
        });
    }

    /** S114 TRONSPHONE: copies the picked video into dir (jPickVideo), through a ".part" renamed when whole. */
    private void copyVideo(Uri u, File dir, String purpose) {
        try {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_").replaceAll("^\\.+", "");
            String lower = name.toLowerCase(Locale.ROOT);
            boolean known = false;
            for (String e : VIDEO_EXTS) if (lower.endsWith(e)) known = true;
            if (!known) {  // a name with no video extension (some apps give none): its type says which
                String type = getContentResolver().getType(u);
                String ext = type == null ? null : MimeTypeMap.getSingleton().getExtensionFromMimeType(type);
                if ("video/quicktime".equals(type)) ext = "mov";
                if (ext != null && (ext.equals("mp4") || ext.equals("mov") || ext.equals("mkv"))) { name = name + "." + ext; known = true; }
            }
            if (!known) {
                event(EV_VIDEO_PICKED, false, name + " is not a video the game plays (MP4, MOV, MKV or BIK2)", purpose);
                return;
            }
            dir.mkdirs();
            long need = sizeOf(u);
            if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
                event(EV_VIDEO_PICKED, false, "Not enough free storage for this video: it needs " + (need >> 20) + " MB and the phone has "
                        + (dir.getUsableSpace() >> 20) + " MB free.", purpose);
                return;
            }
            File out = new File(dir, name), part = new File(dir, name + ".part");
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                if (in == null) throw new java.io.IOException("cannot read");
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
            }
            out.delete();
            if (!part.renameTo(out)) {
                part.delete();
                event(EV_VIDEO_PICKED, false, "The video could not be saved", purpose);
                return;
            }
            event(EV_VIDEO_PICKED, true, name, purpose);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a vanished file, a full phone ...)
            Log.w(TAG, "launcher: video copy failed", t);
            event(EV_VIDEO_PICKED, false, "The video could not be copied: " + t.getMessage(), purpose);
        }
    }

    /** Lane 286: a one-line text box (renaming a song). The answer is EV_TEXT with the same tag. */
    public void jPromptText(String title, String initial, String tag) {
        runOnUiThread(() -> {
            final EditText box = new EditText(this);
            box.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
            box.setText(initial);
            box.setSelection(box.getText().length());
            new AlertDialog.Builder(this).setTitle(title).setView(box)
                    .setPositiveButton("OK", (d, w) -> event(EV_TEXT, true, box.getText().toString(), tag))
                    .setNegativeButton("Cancel", (d, w) -> event(EV_TEXT, false, "", tag))
                    .setOnCancelListener(d -> event(EV_TEXT, false, "", tag)).show();
        });
    }

    private static boolean isSongName(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        for (String e : SONG_EXTS) if (n.endsWith(e)) return true;
        return false;
    }

    private static String extOf(String name) {
        int dot = name.lastIndexOf('.');
        return dot < 0 ? "" : name.substring(dot).toLowerCase(Locale.ROOT);
    }

    /** Copies the picked songs into dir (lane 286). A "x.part" file first, renamed when whole, so a stopped copy leaves no half song. */
    private void copySongs(ArrayList<Uri> uris, File dir, String purpose) {
        try {
            copySongsImpl(uris, dir, purpose);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a null name, a vanished file ...)
            Log.w(TAG, "launcher: song copy crashed", t);
            event(EV_SONGS_ADDED, false, "The songs could not be copied: " + t, purpose);
        }
    }

    private void copySongsImpl(ArrayList<Uri> uris, File dir, String purpose) {
        final String stem = purpose.startsWith("@") ? "" : purpose;  // "" = keep each file's name
        dir.mkdirs();
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
            event(EV_SONGS_ADDED, false, "Not enough free storage for these songs: they need " + (need >> 20) + " MB and the phone has "
                    + (dir.getUsableSpace() >> 20) + " MB free.", purpose);
            return;
        }
        int copied = 0, skipped = 0;
        String failed = null;  int failedCount = 0;  // the first failed name and how many
        for (Uri u : uris) {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_").replaceAll("^\\.+", "");
            if (!isSongName(name)) { skipped++; continue; }
            String target = stem.isEmpty() ? name : stem + extOf(name);
            File out = new File(dir, target), part = new File(dir, target + ".part");
            if (stem.isEmpty() && out.exists()) {  // the same file name again: a second copy keeps both
                int dot = name.lastIndexOf('.');
                String base = name.substring(0, dot), ext = name.substring(dot);
                for (int k = 2; out.exists() && k < 100; k++) out = new File(dir, base + " (" + k + ")" + ext);
            }
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                if (in == null) throw new java.io.IOException("cannot read");
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
            } catch (Exception e) {
                Log.w(TAG, "launcher: song copy failed for " + u, e);
                part.delete();
                if (failed == null) failed = name;  failedCount++;
                continue;
            }
            if (!stem.isEmpty()) for (String e : SONG_EXTS) new File(dir, stem + e).delete();  // (lane 297b: dir is the theme STAGING folder; the earlier theme in the music folder is replaced by the app only after this file converts)
            if (part.renameTo(out)) copied++;
            else { part.delete(); if (failed == null) failed = name;  failedCount++; }
        }
        String msg = copied + " song(s) added" + (skipped > 0 ? ", " + skipped + " not a song file (mp3, m4a, wav, flac, ogg, opus, aac, wma)" : "")
                + (failed != null ? ", " + (failedCount > 1 ? failed + " and " + (failedCount - 1) + " more" : failed) + " failed" : "");
        event(EV_SONGS_ADDED, copied > 0, msg, purpose);  // ok = something was copied (the rest is in the message)
    }

    /** S113 ANDLOGO: copies the picked pictures into dir (jPickLogos). Each file through a ".part" first, renamed when whole. */
    private void copyLogos(ArrayList<Uri> uris, File dir) {
        try {
            copyLogosImpl(uris, dir);
        } catch (Throwable t) {  // never an uncaught exception on the copy thread (a vanished file, a picture too big to decode ...)
            Log.w(TAG, "launcher: logo copy crashed", t);
            event(EV_LOGOS_PICKED, false, "The pictures could not be copied: " + t, null);
        }
    }

    private void copyLogosImpl(ArrayList<Uri> uris, File dir) {
        dir.mkdirs();
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < 2 * need + (64L << 20)) {
            event(EV_LOGOS_PICKED, false, "Not enough free storage for these pictures: the phone has " + (dir.getUsableSpace() >> 20)
                    + " MB free.", null);
            return;
        }
        final long stamp = System.currentTimeMillis();
        int added = 0, notPicture = 0, failedCount = 0;
        String failed = null;
        for (int k = 0; k < uris.size(); k++) {
            Uri u = uris.get(k);
            String name = displayName(u);
            String ext = extOf(name);
            if (ext.length() < 2 || ext.length() > 6) {  // no extension in the name: the type's
                String mime = getContentResolver().getType(u);
                String e = mime == null ? null : MimeTypeMap.getSingleton().getExtensionFromMimeType(mime);
                ext = e == null ? ".img" : "." + e.toLowerCase(Locale.ROOT);
            }
            String base = String.format(Locale.ROOT, "pick%d_%02d", stamp, k + 1);
            File orig = new File(dir, base + ".orig" + ext), png = new File(dir, base + ".png"), part = new File(dir, base + ".part");
            try {
                try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(part)) {
                    if (in == null) throw new java.io.IOException("cannot read");
                    byte[] buf = new byte[1 << 20];
                    for (int n; (n = in.read(buf)) > 0; ) o.write(buf, 0, n);
                }
                if (!part.renameTo(orig)) throw new java.io.IOException("cannot rename");
                // The picture the game reads: Android's decoder (JPEG, PNG, WebP, HEIF, GIF, BMP ...), under 2048 px a side, as a PNG.
                // (S113 ANDLOGO review) ImageDecoder (API 28, the app's minimum), not BitmapFactory: it turns the picture upright by its
                // EXIF orientation. A phone camera's JPEG is stored sideways with an orientation tag, which BitmapFactory ignores.
                Bitmap bm;
                try {
                    bm = ImageDecoder.decodeBitmap(ImageDecoder.createSource(orig), (decoder, info, source) -> {
                        decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);  // (compress reads the pixels back)
                        int big = Math.max(info.getSize().getWidth(), info.getSize().getHeight()), sample = 1;
                        while (big / (sample * 2) >= 1024) sample *= 2;
                        decoder.setTargetSampleSize(sample);
                    });
                } catch (ImageDecoder.DecodeException notDecodable) {  // not a picture this phone can open
                    bm = null;
                }
                if (bm == null) {
                    orig.delete();
                    notPicture++;
                    continue;
                }
                try (OutputStream o = new FileOutputStream(part)) {
                    if (!bm.compress(Bitmap.CompressFormat.PNG, 100, o)) throw new java.io.IOException("cannot write the PNG");
                } finally {
                    bm.recycle();
                }
                if (!part.renameTo(png)) throw new java.io.IOException("cannot rename");
                added++;
            } catch (Exception e) {
                Log.w(TAG, "launcher: logo copy failed for " + u, e);
                part.delete();
                orig.delete();
                png.delete();
                if (failed == null) failed = name;
                failedCount++;
            }
        }
        String msg = added + " picture(s) added" + (notPicture > 0 ? ", " + notPicture + " not a picture the phone can open" : "")
                + (failed != null ? ", " + (failedCount > 1 ? failed + " and " + (failedCount - 1) + " more" : failed) + " failed" : "");
        event(EV_LOGOS_PICKED, added > 0, msg, null);
    }

    public void jShare(String[] paths) {
        runOnUiThread(() -> {
            ArrayList<Uri> uris = new ArrayList<>();
            ClipData clip = null;
            for (String p : paths) {
                File f = new File(p);
                if (!f.isFile()) continue;
                try {
                    Uri u = FileShareProvider.uriFor(filesDir(), f);
                    uris.add(u);
                    if (clip == null) clip = ClipData.newRawUri(f.getName(), u);
                    else clip.addItem(new ClipData.Item(u));
                } catch (Exception e) {
                    Log.w(TAG, "launcher: cannot share " + p, e);
                }
            }
            if (uris.isEmpty()) {
                event(EV_MESSAGE, false, "No log to share yet", null);
                return;
            }
            boolean zip = uris.size() == 1 && uris.get(0).getPath() != null && uris.get(0).getPath().endsWith(".zip");
            Intent send = new Intent(Intent.ACTION_SEND_MULTIPLE).setType(zip ? "application/zip" : "text/plain")
                    .putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris)
                    .putExtra(Intent.EXTRA_SUBJECT, "WWE 2K14 log")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            send.setClipData(clip);
            startActivity(Intent.createChooser(send, "Share the log"));
        });
    }

    // S115 SLOTPHONE: EXPORT of one save slot. The launcher wrote the zip (saveslots::Export) at `zip`; Android's "save as" places a copy where
    // the player picks (EV_SAVES_EXPORTED). Nothing is answered when the player cancels.
    public void jExportSaves(String zip) {
        runOnUiThread(() -> {
            pendingDir = zip;
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("application/zip").putExtra(Intent.EXTRA_TITLE, new File(zip).getName());
            startActivityForResult(i, REQ_EXPORT);
        });
    }

    // S115 SLOTPHONE: IMPORT: the picked zip copied to `dest` (the launcher reads it there: saveslots::Inspect / Import); EV_SAVES_IMPORTED.
    public void jImportSaves(String dest) {
        runOnUiThread(() -> {
            pendingDir = dest;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            startActivityForResult(i, REQ_IMPORT);
        });
    }

    /** Session 98: the tron previews zip (EV_TRONZIP_PICKED: its address and name; the native side opens it with jOpenFd). */
    public void jPickTronZip() {
        runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivityForResult(i, REQ_TRONZIP);
        });
    }

    // ------------------------------------------------------------------ S113 ANDSTORE / S112 APPFOLDER: the player's files (UserFolder.java)

    /**
     * state ("app", or "migrate": a 0.5.x shared folder not copied in yet), the folder of mods / dlc / game, the save folder, the 0.5.x
     * folder's path ("" = none), "1" when a copy was started and can continue with the grant it has, the 0.5.x folder START FRESH left
     * on record ("" = none; S112 FOLDERPOP review: SAVES' COPY MY OLD FILES) (mobile_platform.h GetUserFolder).
     */
    public String[] jUserFolder() {
        String old = UserFolder.oldShared(this);
        String declined = old == null ? UserFolder.declined(this) : null;
        List<String> j = FolderMigration.journal(UserFolder.appDir(this));
        boolean resume = (old != null || declined != null) && j.size() >= 2
                && (j.contains(FolderMigration.COPIED) || DocTree.granted(this, Uri.parse(j.get(0))));
        return new String[] {UserFolder.state(this), UserFolder.root(this).getAbsolutePath(), UserFolder.saves(this).getAbsolutePath(),
                old != null ? old : "", resume ? "1" : "", declined != null ? declined : ""};
    }

    /**
     * S112 APPFOLDER (state "migrate" only). how: "pick" (Android's folder picker opened at the 0.5.x folder: the copy starts from its
     * answer), "continue" (the copy an app kill or a failure stopped, with the grant it has; the picker when that grant is gone), "skip"
     * (start without the old files: they stay where they are, and on record). S112 FOLDERPOP review, state "app" with a folder START FRESH
     * left on record: "later" (SAVES' COPY MY OLD FILES: as "continue", the picker opened at that folder). Ends with EV_USER_FOLDER.
     */
    public void jChangeUserFolder(String how) {
        runOnUiThread(() -> {
            final String shared = UserFolder.oldShared(this);
            final String old = shared != null ? shared : "later".equals(how) ? UserFolder.declined(this) : null;
            if (old == null || ("skip".equals(how) && shared == null)) {
                event(EV_USER_FOLDER, false, "", null);
                return;
            }
            final File app = UserFolder.appDir(this);
            if ("skip".equals(how)) {
                new Thread(() -> {  // (a stopped copy's staging can be large: deleted off the UI thread)
                    List<String> j = FolderMigration.journal(app);
                    FolderMigration.Result r = FolderMigration.skip(app);
                    Log.i(TAG, "launcher: old files folder skipped: " + r.message);
                    folderDone(j.size() >= 2 ? Uri.parse(j.get(0)) : null, j.size() >= 2 ? j.get(1) : null, r);
                }, "wwe2k14-old-files").start();
                return;
            }
            if ("continue".equals(how) || "later".equals(how)) {
                List<String> j = FolderMigration.journal(app);
                // (review) a copy checked whole ("copied") only has its install left: it reads nothing, so it needs no grant
                if (j.size() >= 2 && (j.contains(FolderMigration.COPIED) || DocTree.granted(this, Uri.parse(j.get(0))))) {
                    startMigration(Uri.parse(j.get(0)), j.get(1), false);
                    return;
                }
            }
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).putExtra(android.provider.DocumentsContract.EXTRA_INITIAL_URI,
                    DocTree.initialUri(old));
            try {
                startActivityForResult(i, REQ_FOLDER);
            } catch (Exception e) {
                Log.w(TAG, "launcher: no folder picker", e);
                event(EV_USER_FOLDER, false, "This phone has no folder picker, so the old files can't be copied in: START FRESH keeps them "
                        + "where they are.", null);
            }
        });
    }

    // The copy on its own thread (it can take minutes): the picked folder resolved to the files folder of ours in it (picked = true), the
    // journal begun, a progress line every 2 s, then EV_USER_FOLDER. Nothing else may write the player's folder meanwhile.
    private void startMigration(Uri tree, String id, boolean picked) {
        String busy = copiesRunning.get() > 0 ? "Files are still being copied in (DLC, songs or a save): copy your old files when that is done."
                : processAlive(":game") ? "The game is still running: close it, then copy your old files."
                : processAlive(":viewer") ? "The Arena Viewer / Superstar Importer is still open: close it, then copy your old files." : null;
        if (busy != null) {
            event(EV_USER_FOLDER, false, busy, null);
            return;
        }
        event(EV_MESSAGE, true, "Copying your files from the old folder...", null);
        final File app = UserFolder.appDir(this);
        new Thread(() -> {
            FolderMigration.Result r;
            String rootId = null;
            try {
                rootId = picked ? filesRootIn(tree, id) : id;
                if (rootId == null)
                    r = new FolderMigration.Result(false, "That is not your WWE 2K14 folder: choose the WWE 2K14 folder in Download (or the one "
                            + "you chose in the last version).");
                else if (!FolderMigration.begin(app, tree.toString(), rootId))
                    r = new FolderMigration.Result(false, "The app's own folder is not writable: nothing was copied.");
                else
                    r = FolderMigration.run(app, treeSource(new DocTree(this, tree, rootId)), (done, total) -> {
                        long now = System.currentTimeMillis();
                        if (now - moveSaidAt < 2000) return;
                        moveSaidAt = now;
                        event(EV_MESSAGE, true, "Copying your files: " + (done >> 20) + " of " + (total >> 20) + " MB", null);
                    });
            } catch (Throwable t) {  // (never an uncaught exception on the copy's thread)
                Log.w(TAG, "launcher: old files copy failed", t);
                r = new FolderMigration.Result(false, "The copy stopped (" + t + "). Nothing was changed.");
            }
            Log.i(TAG, "launcher: old files " + (r.ok ? "copied" : "not copied") + ": " + r.message);
            folderDone(tree, rootId, r);
        }, "wwe2k14-old-files").start();
    }

    // The end of a copy or a skip (EV_USER_FOLDER). (review) A disc image the copy left in the old folder (FolderMigration.leaveImages:
    // Result.gameRel) is read from there through this grant, as a picked game file is (b = its document address, a tab, its name: the
    // native side's kUserFolder takes it as the game file when none is chosen); so that grant is kept. Otherwise a done copy hands it back.
    private void folderDone(Uri tree, String rootId, FolderMigration.Result r) {
        String game = null;
        if (r.ok && r.gameRel != null && tree != null && rootId != null) {
            Uri u = new DocTree(this, tree, rootId).uri(r.gameRel);
            if (u != null) game = u + "\t" + r.gameRel.substring(r.gameRel.lastIndexOf('/') + 1);
        }
        if (r.ok && game == null && tree != null) releaseGrant(tree);
        event(EV_USER_FOLDER, r.ok, r.message, game);
    }

    // The files folder of ours in the picked folder: the picked one when it holds 0.5.x's marker or is the 0.5.x folder itself, else its
    // WWE 2K14 folder when that holds the marker (the player picked Download). null = neither.
    private String filesRootIn(Uri tree, String pickedId) {
        if (pickedId == null) return null;
        DocTree t = new DocTree(this, tree, pickedId);
        if (t.stat(UserFolder.MARKER)[0] == DocTree.FILE) return pickedId;
        if (t.stat(DocIds.ROOT_NAME + "/" + UserFolder.MARKER)[0] == DocTree.FILE) return DocIds.childId(pickedId, DocIds.ROOT_NAME);
        String old = UserFolder.oldShared(this);
        if (old == null) old = UserFolder.declined(this);  // (S112 FOLDERPOP review: COPY MY OLD FILES after START FRESH)
        return old != null && pickedId.equals(DocIds.idForPath(old)) ? pickedId : null;
    }

    // FolderMigration's view of the picked folder: DocTree's listing rows and descriptors.
    private static FolderMigration.Source treeSource(DocTree t) {
        return new FolderMigration.Source() {
            @Override
            public List<FolderMigration.Entry> list(String rel) {
                String[] rows = t.list(rel);
                if (rows == null) return null;
                List<FolderMigration.Entry> out = new ArrayList<>();
                for (String row : rows) {
                    FolderMigration.Entry e = FolderMigration.parseRow(row);
                    if (e != null) out.add(e);
                }
                return out;
            }

            @Override
            public InputStream open(String rel) throws java.io.IOException {
                int fd = t.open(rel, "r");
                if (fd < 0) throw new java.io.IOException("cannot open " + rel);
                return new ParcelFileDescriptor.AutoCloseInputStream(ParcelFileDescriptor.adoptFd(fd));
            }
        };
    }

    // A done copy (or a skip) needs the old folder no more: its grant is handed back (the phone's list of folders the app may read).
    private void releaseGrant(Uri tree) {
        try {
            getContentResolver().releasePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
        } catch (Exception e) {
            Log.w(TAG, "launcher: could not hand back the grant on " + tree, e);
        }
    }

    /** GET the address (GitHub's latest release) on a thread; the body and the HTTP status go back as EV_UPDATE. */
    public void jCheckUpdate(String address) {
        new Thread(() -> {
            String body = "";
            int status = 0;
            HttpURLConnection c = null;
            try {
                // Session 81 test hook, development builds only (android:debuggable): files/update_test.json is a
                // release list as GitHub would answer, so the update screens can be tried without a real release.
                File test = new File(getExternalFilesDir(null), "update_test.json");
                if (isDebuggableBuild() && test.isFile()) {
                    byte[] raw = java.nio.file.Files.readAllBytes(test.toPath());
                    event(EV_UPDATE, true, new String(raw, StandardCharsets.UTF_8), "200");
                    return;
                }
                c = (HttpURLConnection) new URL(address).openConnection();
                c.setConnectTimeout(6000);
                c.setReadTimeout(6000);
                c.setRequestProperty("Accept", "application/vnd.github+json");
                c.setRequestProperty("X-GitHub-Api-Version", "2022-11-28");
                c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                status = c.getResponseCode();
                if (status == 200) {
                    try (InputStream in = c.getInputStream()) {
                        ByteArrayOutputStream out = new ByteArrayOutputStream();
                        byte[] buf = new byte[16384];
                        for (int n; (n = in.read(buf)) > 0 && out.size() < (4 << 20); ) out.write(buf, 0, n);
                        body = new String(out.toByteArray(), StandardCharsets.UTF_8);
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "launcher: update check failed", e);
            } finally {
                if (c != null) c.disconnect();
            }
            event(EV_UPDATE, status == 200, body, Integer.toString(status));
        }, "wwe2k14-update").start();
    }

    // Session 81 (Jarrod): the launcher installs its own updates. The player presses UPDATE NOW; the APK is downloaded
    // to Android/data/<package>/files/update/, checked against GitHub's SHA-256 and then handed to Android's own
    // installer (one tap on its "Update this app?" screen; the first time the player also allows installs from this
    // app). Updates only install over the same signing key. Any failure is an EV_UPDATE_DOWNLOADED with the reason.
    private static final String UPDATE_PREFIX = "https://github.com/Jarrodfeng/wwe2k14-recomp/releases/download/";

    private boolean isDebuggableBuild() {
        return (getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0;
    }

    private File updateDir() {
        File base = getExternalFilesDir(null);
        return base == null ? null : new File(base, "update");
    }

    /** arg = "ADDRESS SHA256". Progress goes back as EV_UPDATE_PROGRESS ("done total"). */
    public void jDownloadUpdate(String arg) {
        new Thread(() -> {
            String err = null;
            File dir = updateDir();
            File part = dir == null ? null : new File(dir, "update.apk.part"), apk = dir == null ? null : new File(dir, "update.apk");
            HttpURLConnection c = null;
            try {
                String[] p = arg.split(" ");
                // (a development build also takes file:/// addresses: a test APK pushed into the app's own folder)
                if (dir == null || p.length != 2 || !(p[0].startsWith(UPDATE_PREFIX) || (isDebuggableBuild() && p[0].startsWith("file:///")))) throw new java.io.IOException("unexpected download address");
                dir.mkdirs();
                if (apk.exists()) apk.delete();
                InputStream src;
                long total;
                if (p[0].startsWith("file:///")) {  // development builds: a file in the app's own folder (test hook)
                    File f = new File(p[0].substring(7));
                    src = new java.io.FileInputStream(f);
                    total = f.length();
                } else {
                    c = (HttpURLConnection) new URL(p[0]).openConnection();
                    c.setConnectTimeout(10000);
                    c.setReadTimeout(20000);
                    c.setRequestProperty("User-Agent", "wwe2k14-launcher-android");
                    int status = c.getResponseCode();
                    if (status != 200) throw new java.io.IOException("GitHub answered " + status);
                    total = c.getContentLengthLong();
                    src = c.getInputStream();
                }
                long done = 0, last = 0;
                java.security.MessageDigest md = java.security.MessageDigest.getInstance("SHA-256");
                try (InputStream in = src; OutputStream out = new FileOutputStream(part)) {
                    byte[] buf = new byte[65536];
                    for (int n; (n = in.read(buf)) > 0; ) {
                        out.write(buf, 0, n);
                        md.update(buf, 0, n);
                        done += n;
                        long now = System.currentTimeMillis();
                        if (now - last > 300) {
                            last = now;
                            event(EV_UPDATE_PROGRESS, true, done + " " + total, null);
                        }
                    }
                }
                StringBuilder hex = new StringBuilder();
                for (byte b : md.digest()) hex.append(String.format(Locale.ROOT, "%02x", b));
                if (!hex.toString().equalsIgnoreCase(p[1]))
                    throw new java.io.IOException("the download did not match GitHub's checksum; nothing was changed");
                if (!part.renameTo(apk)) throw new java.io.IOException("the download could not be saved");
            } catch (Exception e) {
                Log.w(TAG, "launcher: update download failed", e);
                err = (e.getMessage() == null ? e.toString() : e.getMessage());
                if (part != null) part.delete();
            } finally {
                if (c != null) c.disconnect();
            }
            event(EV_UPDATE_DOWNLOADED, err == null, err == null ? "" : err, null);
        }, "wwe2k14-update-dl").start();
    }

    /** Hands the downloaded APK to Android's installer. */
    public void jInstallUpdate() {
        runOnUiThread(() -> {
            try {
                File dir = updateDir();
                File apk = dir == null ? null : new File(dir, "update.apk");
                if (apk == null || !apk.isFile()) {
                    event(EV_MESSAGE, false, "The update file is gone: download it again", null);
                    return;
                }
                if (Build.VERSION.SDK_INT >= 26 && !getPackageManager().canRequestPackageInstalls()) {
                    event(EV_MESSAGE, true, "Allow installs from this app, then come back and press INSTALL again", null);
                    startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + getPackageName())));
                    return;
                }
                Uri u = FileShareProvider.uriFor(getExternalFilesDir(null), apk);
                startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(u, "application/vnd.android.package-archive")
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK));
            } catch (Exception e) {
                Log.w(TAG, "launcher: update install failed", e);
                event(EV_MESSAGE, false, "The update could not be started: " + e.getMessage(), null);
            }
        });
    }

    /** The app is up to date (an update was installed or none was needed): the downloaded file is not needed any more. */
    public void jClearUpdate() {
        new Thread(() -> {
            File dir = updateDir();
            File[] files = dir == null ? null : dir.listFiles();
            if (files != null) for (File f : files) f.delete();
            if (dir != null) dir.delete();
        }, "wwe2k14-update-clean").start();
    }

    public void jOpenUrl(String url) {
        if (url == null || !url.startsWith("https://github.com/")) return;  // only ever GitHub pages
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
            } catch (Exception e) {
                Log.w(TAG, "launcher: no browser for " + url, e);
            }
        });
    }

    /** PLAY: the game in its own process with these arguments, then the launcher closes. */
    public void jStartGame(String[] args, String gameUri, int[] touch) {
        runOnUiThread(() -> {
            Intent i = new Intent(this, GameActivity.class)
                    .putExtra(GameActivity.EXTRA_ARGS, args)
                    .putExtra(GameActivity.EXTRA_GAME_URI, gameUri)
                    .putExtra(GameActivity.EXTRA_TOUCH, touch);
            // A fresh activity with these arguments, never Android's saved record of an earlier run (a killed :game).
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startingGame = true;
            startActivity(i);
            finish();
        });
    }

    /** Session 98 (Arena Viewer phone port): ARENA VIEWER - ViewerActivity (its own process) over the launcher, which stays below. */
    // Session 98 stage C review: a one-time token in the app's files folder proves the extras come from here (ViewerActivity is
    // exported for adb; it ignores extras without the matching token and deletes the file).
    public void jStartViewer(String[] args, String gameUri) {
        runOnUiThread(() -> {
            String token = java.util.UUID.randomUUID().toString();
            try (OutputStream out = new FileOutputStream(new File(filesDir(), ViewerActivity.LAUNCH_TOKEN_FILE))) {
                out.write(token.getBytes(StandardCharsets.UTF_8));
            } catch (Exception e) {
                Log.w(TAG, "launcher: cannot write the viewer's launch token", e);
                event(EV_MESSAGE, true, "The Arena Viewer could not be started (the app's files folder is not writable).", null);
                return;
            }
            startActivity(new Intent(this, ViewerActivity.class)
                    .putExtra(ViewerActivity.EXTRA_ARGS, args)
                    .putExtra(ViewerActivity.EXTRA_GAME_URI, gameUri)
                    .putExtra(ViewerActivity.EXTRA_LAUNCH_TOKEN, token));
        });
    }

    /** Session 74: MOVE THE CONTROLS (TouchEditActivity) with the launcher's Size and Opacity. */
    public void jEditTouch(int[] look) {
        runOnUiThread(() -> startActivity(new Intent(this, TouchEditActivity.class)
                .putExtra(TouchEditActivity.EXTRA_LOOK, look)));
    }

    public void jQuit() {
        runOnUiThread(this::finish);
    }

    // ------------------------------------------------------------------ picker answers

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                String n = c.getString(0);
                if (n != null && !n.isEmpty()) return n;
            }
        } catch (Exception ignored) {
        }
        String s = uri.getLastPathSegment();
        return s != null ? s : "file";
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);  // SDL's own file dialogs
        final boolean ok = resultCode == RESULT_OK && data != null;
        switch (requestCode) {
            case REQ_GAME: {
                if (!ok || data.getData() == null) { event(EV_GAME_PICKED, false, null, null); return; }
                Uri uri = data.getData();
                try {
                    getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                } catch (SecurityException e) {
                    Log.w(TAG, "launcher: no lasting permission for " + uri, e);
                    // Session 95 (LADDER): without lasting permission the file works now and fails at the next start: say so.
                    event(EV_MESSAGE, true, "Android would not keep access to that file. Choose it again from the phone's own storage (not a cloud or app folder).", null);
                    return;  // not accepted: it would work now and fail at the next start (and the message must stay on screen)
                }
                event(EV_GAME_PICKED, true, uri.toString(), displayName(uri));
                return;
            }
            case REQ_DLC: {
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                final String dir = pendingDir;
                event(EV_MESSAGE, true, "Copying " + uris.size() + " file(s)...", null);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    try {
                        copyDlc(uris, new File(dir));
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-dlc").start();
                return;
            }
            case REQ_EXPORT: {  // S115 SLOTPHONE: the launcher's export zip copied to the picked place, then deleted
                if (!ok || data.getData() == null) {  // cancelled: the launcher's zip goes too (S115 SLOTPHONE review: nothing left behind)
                    if (pendingDir != null) new File(pendingDir).delete();
                    return;
                }
                final Uri uri = data.getData();
                final File zip = new File(pendingDir);
                new Thread(() -> {
                    try (InputStream in = new java.io.FileInputStream(zip); OutputStream out = getContentResolver().openOutputStream(uri, "w")) {
                        if (out == null) throw new java.io.IOException("that place cannot be written");
                        byte[] buf = new byte[1 << 16];
                        long n = 0;
                        for (int r; (r = in.read(buf)) > 0; n += r) out.write(buf, 0, r);
                        event(EV_SAVES_EXPORTED, true, "Save exported (" + (n + 1023) / 1024 + " KB)", null);
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: export failed", e);
                        try {  // (review) the place "save as" made holds a cut-off zip: it goes (an import of it would be refused anyway)
                            android.provider.DocumentsContract.deleteDocument(getContentResolver(), uri);
                        } catch (Exception ignored) {
                        }
                        event(EV_SAVES_EXPORTED, false, "Export failed: " + e.getMessage(), null);
                    } finally {
                        zip.delete();
                    }
                }, "wwe2k14-export").start();
                return;
            }
            case REQ_IMPORT: {  // S115 SLOTPHONE: the picked zip copied whole to the launcher's file (.part, then renamed), then answered
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                final File dest = new File(pendingDir);
                final String name = displayName(uri);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    File part = new File(dest.getPath() + ".part");
                    try {
                        File parent = dest.getParentFile();
                        if (parent != null) parent.mkdirs();
                        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(part)) {
                            if (in == null) throw new java.io.IOException("the picked file cannot be read");
                            byte[] buf = new byte[1 << 16];
                            for (int r; (r = in.read(buf)) > 0; ) out.write(buf, 0, r);
                        }
                        if (dest.exists() && !dest.delete()) throw new java.io.IOException("the last picked zip cannot be replaced");
                        if (!part.renameTo(dest)) throw new java.io.IOException("the copy cannot be put in place");
                        event(EV_SAVES_IMPORTED, true, dest.getAbsolutePath(), name);
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: import copy failed", e);
                        part.delete();
                        event(EV_SAVES_IMPORTED, false, "The zip could not be read: " + e.getMessage(), null);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-import").start();
                return;
            }
            case REQ_DRIVER: {
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                final File dir = new File(pendingDir);
                final String name = displayName(uri);
                event(EV_MESSAGE, true, "Adding " + name + "...", null);
                new Thread(() -> {
                    DriverImport.Result r;
                    try (InputStream in = getContentResolver().openInputStream(uri)) {
                        if (in == null) throw new java.io.IOException("cannot read");
                        r = DriverImport.run(in, name, dir);
                    } catch (Exception e) {
                        Log.w(TAG, "launcher: driver import failed", e);
                        r = new DriverImport.Result();
                        r.message = "Could not read " + name + ": " + e.getMessage();
                    }
                    event(EV_DRIVER_IMPORTED, r.ok, r.message, r.folder);
                }, "wwe2k14-driver").start();
                return;
            }
            case REQ_SONGS: {  // lane 286 (custom music)
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                if (uris.isEmpty()) return;
                final String dir = pendingDir, purpose = pendingStem;
                if (dir == null) return;
                event(EV_MESSAGE, true, "Copying " + uris.size() + " song(s)...", null);
                copiesRunning.incrementAndGet();  // S113 ANDSTORE review: a move waits for it
                new Thread(() -> {
                    try {
                        copySongs(uris, new File(dir), purpose);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-songs").start();
                return;
            }
            case REQ_LOGOS: {  // S113 ANDLOGO (MODS > LOGOS)
                if (!ok) return;
                ArrayList<Uri> uris = new ArrayList<>();
                if (data.getClipData() != null)
                    for (int k = 0; k < data.getClipData().getItemCount(); k++) uris.add(data.getClipData().getItemAt(k).getUri());
                else if (data.getData() != null) uris.add(data.getData());
                final String dir = pendingLogoDir;
                if (uris.isEmpty() || dir == null) return;
                event(EV_MESSAGE, true, "Copying " + uris.size() + " picture(s)...", null);
                new Thread(() -> copyLogos(uris, new File(dir)), "wwe2k14-logos").start();  // (into the app's own folder: no move waits for it)
                return;
            }
            case REQ_VIDEO: {  // S114 TRONSPHONE (MODS > TRONS)
                final String dir = pendingDir, purpose = pendingStem;
                if (!ok || data.getData() == null || dir == null) {
                    event(EV_VIDEO_PICKED, false, "", purpose);  // (cancelled: the launcher says nothing)
                    return;
                }
                final Uri uri = data.getData();
                event(EV_MESSAGE, true, "Copying the video...", null);
                copiesRunning.incrementAndGet();  // (into the player's files folder, beside titantron: a move of that folder waits for it)
                new Thread(() -> {
                    try {
                        copyVideo(uri, new File(dir), purpose);
                    } finally {
                        copiesRunning.decrementAndGet();
                    }
                }, "wwe2k14-video").start();
                return;
            }
            case REQ_TRONZIP: {  // Session 98 (IMPORT TRON PREVIEWS)
                if (!ok || data.getData() == null) return;
                final Uri uri = data.getData();
                event(EV_TRONZIP_PICKED, true, uri.toString(), displayName(uri));
                return;
            }
            case REQ_FOLDER: {  // S112 APPFOLDER: the folder picker's answer (the 0.5.x folder to copy in)
                if (!ok || data.getData() == null) {
                    event(EV_USER_FOLDER, false, "", null);  // (cancelled: the launcher shows the same screen again)
                    return;
                }
                Uri tree = data.getData();
                if (!DocTree.persist(this, tree)) {
                    event(EV_USER_FOLDER, false, "That place can't be used: choose the WWE 2K14 folder on the phone's own storage (Download) or "
                            + "its SD card.", null);
                    return;
                }
                String picked;
                try {
                    picked = android.provider.DocumentsContract.getTreeDocumentId(tree);
                } catch (Exception e) {
                    picked = null;
                }
                startMigration(tree, picked, true);
                return;
            }
            default:
                break;
        }
    }

    private long sizeOf(Uri u) {
        try (Cursor c = getContentResolver().query(u, new String[] {OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getLong(0);
        } catch (Exception ignored) {
        }
        return 0;
    }

    private void copyDlc(ArrayList<Uri> uris, File dir) {
        try {
            copyDlcImpl(uris, dir);
        } catch (Throwable t) {
            Log.w(TAG, "launcher: DLC copy crashed", t);
            event(EV_DLC_ADDED, false, "The files could not be copied: " + t, null);
        }
    }

    private void copyDlcImpl(ArrayList<Uri> uris, File dir) {
        dir.mkdirs();
        // Session 95 (LADDER): the free space is checked before the copy starts, so a full phone says so instead of leaving half a file.
        long need = 0;
        for (Uri u : uris) need += sizeOf(u);
        if (need > 0 && dir.getUsableSpace() < need + (64L << 20)) {
            event(EV_DLC_ADDED, false, "Not enough free storage for these files: they need " + (need >> 20) + " MB and the phone has "
                    + (dir.getUsableSpace() >> 20) + " MB free. Free some space and try again.", null);
            return;
        }
        int copied = 0;
        long bytes = 0;
        String failed = null;
        for (Uri u : uris) {
            String name = displayName(u).replaceAll("[\\\\/:*?\"<>|]", "_");
            File out = new File(dir, name);
            try (InputStream in = getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(out)) {
                if (in == null) throw new java.io.IOException("cannot read");
                byte[] buf = new byte[1 << 20];
                for (int n; (n = in.read(buf)) > 0; ) { o.write(buf, 0, n); bytes += n; }
                copied++;
            } catch (Exception e) {
                Log.w(TAG, "launcher: DLC copy failed for " + u, e);
                out.delete();
                failed = name;
            }
        }
        String msg = "Copied " + copied + " of " + uris.size() + " file(s), " + (bytes >> 20) + " MB"
                + (failed != null ? " (" + failed + " failed)" : "");
        event(EV_DLC_ADDED, failed == null, msg, null);
    }
}
