package qz.classic.fixture;
import android.app.Service;
import android.content.ComponentName;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import android.os.Binder;
import android.os.IBinder;

/** Test-only control: change this fixture's own component using the real Android API. */
public final class StandaloneControlService extends Service {
    private final IProbe.Stub control = new IProbe.Stub() {
        public Bundle command(int operation) {
            long identity = Binder.clearCallingIdentity();
            try {
            ComponentName name = new ComponentName(StandaloneControlService.this, StandaloneService.class);
            if (operation == 1 || operation == 2) {
                getPackageManager().setComponentEnabledSetting(name, operation == 1
                    ? PackageManager.COMPONENT_ENABLED_STATE_ENABLED : PackageManager.COMPONENT_ENABLED_STATE_DISABLED,
                    PackageManager.DONT_KILL_APP);
            }
            Bundle result = new Bundle();
            result.putInt("enabledState", getPackageManager().getComponentEnabledSetting(name));
            result.putBoolean("discoverable", getPackageManager().resolveService(
                new Intent("org.afferfree.client.EQUIPMENT").setPackage(getPackageName()), 0) != null);
            return result;
            } finally { Binder.restoreCallingIdentity(identity); }
        }
    };
    public IBinder onBind(Intent intent) { return control; }
}
