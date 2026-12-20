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

            // 5. Copies left by an interrupted import (under the fixed name and under a free name)
            // are removed by the next import that copies, not left behind
            write(new File(profiles, ".qz-import_rider.qzs.part"), "interrupted");
            write(new File(profiles, ".qz-import_1234567890.part"), "interrupted");
            File again = write(new File(elsewhere, "rider.qzs"), PROFILE);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(again), profilesDir);
            check("leftover copy: same path, got '" + path + "'", inProfiles.getAbsolutePath().equals(path));
            check("leftover copy: replaced", PROFILE.equals(read(inProfiles)));
            check("leftover copy: no file left behind", count(profiles) == 1);

            // 6. A checked copy kept with its marker after the old file was deleted (the move
            // failed): the next import, of any file, gives it its real name
            write(new File(profiles, ".qz-import_kept.qzs.part"), OTHER_PROFILE);
            write(new File(profiles, ".qz-import_kept.qzs.ok"), "");
            File second = write(new File(elsewhere, "second.qzs"), PROFILE);
            path = ContentHelper.importContentToAppDir(context, Uri.fromFile(second), profilesDir);
            check("marked copy: the picked file imported, got '" + path + "'",
                  new File(profiles, "second.qzs").getAbsolutePath().equals(path));
            check("marked copy: recovered under its real name",
                  OTHER_PROFILE.equals(read(new File(profiles, "kept.qzs"))));
            check("marked copy: no copy or marker left", leftovers(profiles) == 0);

            // 7. A copy without a marker (an import cut short) is never used, only removed
            write(new File(profiles, ".qz-import_cut.qzs.part"), "[Gen");
            File third = write(new File(elsewhere, "third.qzs"), PROFILE);
            ContentHelper.importContentToAppDir(context, Uri.fromFile(third), profilesDir);
            check("unmarked copy: not used", !new File(profiles, "cut.qzs").exists());
            check("unmarked copy: removed", leftovers(profiles) == 0);

            // 8. A marked copy whose real name is taken by other content (a newer file, or one cut
            // short): the file stays as it is, the copy goes under a free name, nothing is lost
            write(new File(profiles, ".qz-import_rider.qzs.part"), OTHER_PROFILE);
            write(new File(profiles, ".qz-import_rider.qzs.ok"), "");
            File fourth = write(new File(elsewhere, "fourth.qzs"), PROFILE);
            ContentHelper.importContentToAppDir(context, Uri.fromFile(fourth), profilesDir);
            check("marked copy, name taken: the file kept", PROFILE.equals(read(inProfiles)));
            check("marked copy, name taken: the copy under a free name",
                  OTHER_PROFILE.equals(read(new File(profiles, "rider_1.qzs"))));
            check("marked copy, name taken: no copy or marker left", leftovers(profiles) == 0);

            // 9. A marked copy whose real name holds the same content: the copy is dropped
            write(new File(profiles, ".qz-import_rider.qzs.part"), PROFILE);
            write(new File(profiles, ".qz-import_rider.qzs.ok"), "");
            File fifth = write(new File(elsewhere, "fifth.qzs"), PROFILE);
            ContentHelper.importContentToAppDir(context, Uri.fromFile(fifth), profilesDir);
            check("marked copy, same content: the file kept", PROFILE.equals(read(inProfiles)));
            check("marked copy, same content: no second file", !new File(profiles, "rider_2.qzs").exists());
            check("marked copy, same content: no copy or marker left", leftovers(profiles) == 0);
            // rider, kept, second, third, fourth, rider_1, fifth
            check("all cases: the expected files only, got " + count(profiles), count(profiles) == 7);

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

    private static int leftovers(File dir) {
        int n = 0;
        File[] files = dir.listFiles();
        if (files != null) {
            for (File file : files) {
                if (file.getName().startsWith(".qz-import_"))
                    n++;
            }
        }
        return n;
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
