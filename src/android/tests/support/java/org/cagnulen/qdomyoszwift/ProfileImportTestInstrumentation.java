package org.cagnulen.qdomyoszwift;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.net.Uri;
import android.os.Bundle;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

/**
 * Debug-only regression test of ContentHelper.importContentToAppDir(), the import behind loading a
 * profile or settings file picked with the document picker. No QZ UI is started.
 */
public class ProfileImportTestInstrumentation extends Instrumentation {
    private static final String PROFILE = "[General]\nweight=70\n";
    private static final String OTHER_PROFILE = "[General]\nweight=82\n";

    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        File root = null;
        try {
            Context context = getTargetContext();
            root = new File(context.getFilesDir(), "profile-import-test");
            deleteTree(root);
            File profiles = new File(root, "profiles");
            File elsewhere = new File(root, "elsewhere");
            if (!profiles.mkdirs() || !elsewhere.mkdirs())
                throw new AssertionError("Could not create the test folders in " + root);
            String profilesDir = profiles.getAbsolutePath();

            // 1. The picked document is the file already in the profiles folder
            File inProfiles = write(new File(profiles, "rider.qzs"), PROFILE);
            String path = ContentHelper.importContentToAppDir(context, Uri.fromFile(inProfiles), profilesDir);
            check("picked from the profiles folder: file kept", inProfiles.isFile());
            check("picked from the profiles folder: content kept", PROFILE.equals(read(inProfiles)));
            check("picked from the profiles folder: opens that file, got '" + path + "'",
                  inProfiles.getAbsolutePath().equals(path));
            check("picked from the profiles folder: no extra copy", count(profiles) == 1);

            // 2. A file with the same name and content from another folder: nothing to copy
            File sameContent = write(new File(elsewhere, "rider.qzs"), PROFILE);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(sameContent), profilesDir);
            check("same content: opens the profiles file, got '" + path + "'",
                  inProfiles.getAbsolutePath().equals(path));
            check("same content: no extra copy", count(profiles) == 1);

            // 3. A file with the same name and other content still replaces the old one
            File otherContent = write(new File(elsewhere, "rider.qzs"), OTHER_PROFILE);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(otherContent), profilesDir);
            check("other content: same path, got '" + path + "'", inProfiles.getAbsolutePath().equals(path));
            check("other content: replaced", OTHER_PROFILE.equals(read(inProfiles)));
            check("other content: no extra copy", count(profiles) == 1);

            // 4. The copy fails (the picked document cannot be read): the old file stays as it was
            File unreadable = new File(elsewhere, "rider.qzs");
            if (!unreadable.delete())
                throw new AssertionError("Could not delete " + unreadable);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(unreadable), profilesDir);
            check("copy failed: nothing returned, got '" + path + "'", "".equals(path));
            check("copy failed: old file kept", OTHER_PROFILE.equals(read(inProfiles)));
            check("copy failed: no file left behind", count(profiles) == 1);

            // 5. A copy left by an interrupted import is reused by the next import, not left behind
            write(new File(profiles, ".qz-import_rider.qzs.part"), "interrupted");
            File again = write(new File(elsewhere, "rider.qzs"), PROFILE);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(again), profilesDir);
            check("leftover copy: same path, got '" + path + "'", inProfiles.getAbsolutePath().equals(path));
            check("leftover copy: replaced", PROFILE.equals(read(inProfiles)));
            check("leftover copy: no file left behind", count(profiles) == 1);

            result.putString("qz_profile_import", "PASS");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable error) {
            result.putString("qz_profile_import", "FAIL");
            result.putString("error", android.util.Log.getStackTraceString(error));
            finish(Activity.RESULT_CANCELED, result);
        } finally {
            if (root != null)
                deleteTree(root);
        }
    }

    private static void check(String what, boolean ok) {
        if (!ok)
            throw new AssertionError(what);
    }

    private static File write(File file, String text) throws IOException {
        FileOutputStream out = new FileOutputStream(file);
        try {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        } finally {
            out.close();
        }
        return file;
    }

    private static String read(File file) throws IOException {
        if (!file.isFile())
            return null;
        FileInputStream in = new FileInputStream(file);
        try {
            byte[] bytes = new byte[(int) file.length()];
            int done = 0;
            while (done < bytes.length) {
                int n = in.read(bytes, done, bytes.length - done);
                if (n < 0)
                    break;
                done += n;
            }
            return new String(bytes, 0, done, StandardCharsets.UTF_8);
        } finally {
            in.close();
        }
    }

    private static int count(File dir) {
        File[] files = dir.listFiles();
        return files == null ? 0 : files.length;
    }

    private static void deleteTree(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children)
                deleteTree(child);
        }
        file.delete();
    }
}
