package org.cagnulen.qdomyoszwift;

import android.os.Bundle;
import android.util.Log;
import org.qtproject.qt5.android.bindings.QtActivity;

// CI-only entry: use the real Qt JNI loader, without CustomQtActivity.
public final class PelotonCadenceCiActivity extends QtActivity {
    @Override
    public void onCreate(Bundle state) {
        Log.i("QZPelotonV1CI", "JAVA_ENTRY");
        if (!PelotonCadenceCi.requested(this)) {
            Log.e("QZPelotonV1CI", "FAIL debug replay intent required");
            super.onCreate(state);
            finish();
            return;
        }
        super.onCreate(state);
        Log.i("QZPelotonV1CI", "QT_ACTIVITY_CREATED");
    }
}
