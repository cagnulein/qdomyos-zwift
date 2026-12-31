package org.cagnulen.qdomyoszwift;

import android.os.Build;
import androidx.annotation.Keep;
import com.google.mlkit.genai.common.FeatureStatus;
import com.google.mlkit.genai.prompt.Generation;
import com.google.mlkit.genai.prompt.GenerativeModel;
import com.google.mlkit.genai.prompt.java.GenerativeModelFutures;
import java.util.concurrent.TimeUnit;

/** Called on a Qt worker thread. Never download a model or use a cloud provider. */
@Keep
public final class LocalModel {
    private LocalModel() {}

    /** Runtime capability query; false for missing, downloading, incompatible or unavailable models. */
    @Keep
    public static boolean isAvailable() {
        if (Build.VERSION.SDK_INT < 31) return false;
        try {
            return Nano.isAvailable();
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            return false;
        } catch (Exception | LinkageError unavailable) {
            return false;
        }
    }

    public static String generate(String prompt) {
        if (Build.VERSION.SDK_INT < 31) return "";
        try {
            return Nano.generate(prompt);
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
            return "";
        } catch (Exception | LinkageError unavailable) {
            return "";
        }
    }

    // Isolate references to the optional API from class loading on older devices.
    @android.annotation.TargetApi(31)
    private static final class Nano {
        static boolean isAvailable() throws Exception {
            GenerativeModel model = Generation.INSTANCE.getClient();
            try {
                return isAvailable(GenerativeModelFutures.from(model));
            } finally {
                model.close();
            }
        }

        private static boolean isAvailable(GenerativeModelFutures client) throws Exception {
            return client.checkStatus().get(3, TimeUnit.SECONDS) == FeatureStatus.AVAILABLE;
        }

        static String generate(String prompt) throws Exception {
            GenerativeModel model = Generation.INSTANCE.getClient();
            try {
                GenerativeModelFutures client = GenerativeModelFutures.from(model);
                if (!isAvailable(client)) return "";
                return client.generateContent(prompt).get(17, TimeUnit.SECONDS)
                        .getCandidates().get(0).getText();
            } finally {
                model.close();
            }
        }
    }
}
