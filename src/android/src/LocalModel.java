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
        static String generate(String prompt) throws Exception {
            GenerativeModel model = Generation.INSTANCE.getClient();
            try {
                GenerativeModelFutures client = GenerativeModelFutures.from(model);
                if (client.checkStatus().get(3, TimeUnit.SECONDS) != FeatureStatus.AVAILABLE) return "";
                return client.generateContent(prompt).get(17, TimeUnit.SECONDS)
                        .getCandidates().get(0).getText();
            } finally {
                model.close();
            }
        }
    }
}
