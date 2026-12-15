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
 * Debug-only regression test of ContentHelper.importTrainingProgram(), the import behind
 * "Open train program" -> "Other folders" (issue 5841). No QZ UI is started.
 */
public class TrainingImportTestInstrumentation extends Instrumentation {
    private static final String PROGRAM = "<workout><row speed=\"8\" duration=\"00:01:00\"/></workout>";
    private static final String OTHER_PROGRAM = "<workout><row speed=\"10\" duration=\"00:02:00\"/></workout>";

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
            root = new File(context.getFilesDir(), "training-import-test");
            deleteTree(root);
            File training = new File(root, "training");
            File elsewhere = new File(root, "elsewhere");
            if (!training.mkdirs() || !elsewhere.mkdirs())
                throw new AssertionError("Could not create the test folders in " + root);
            String trainingDir = training.getAbsolutePath();

            // 1. The picked document is the file already in the training folder
            File inTraining = write(new File(training, "program.xml"), PROGRAM);
            String path = ContentHelper.importTrainingProgram(context, Uri.fromFile(inTraining), trainingDir);
            check("picked from the training folder: file kept", inTraining.isFile());
            check("picked from the training folder: content kept", PROGRAM.equals(read(inTraining)));
            check("picked from the training folder: opens that file, got '" + path + "'",
                  inTraining.getAbsolutePath().equals(path));
            check("picked from the training folder: no extra copy", count(training) == 1);

            // 2. Another file with the same name
            File sameName = write(new File(elsewhere, "program.xml"), OTHER_PROGRAM);
            path = ContentHelper.importTrainingProgram(context, Uri.fromFile(sameName), trainingDir);
            check("same name: the training file is not replaced", PROGRAM.equals(read(inTraining)));
            check("same name: imported next to it, got '" + path + "'",
                  new File(training, "program_1.xml").getAbsolutePath().equals(path));
            check("same name: imported content", OTHER_PROGRAM.equals(read(new File(path))));

            // 3. The same file picked again: the earlier copy is reused
            path = ContentHelper.importTrainingProgram(context, Uri.fromFile(sameName), trainingDir);
            check("picked again: earlier copy reused, got '" + path + "'",
                  new File(training, "program_1.xml").getAbsolutePath().equals(path));
            check("picked again: no extra copy", count(training) == 2);

            result.putString("qz_training_import", "PASS");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable error) {
            result.putString("qz_training_import", "FAIL");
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
