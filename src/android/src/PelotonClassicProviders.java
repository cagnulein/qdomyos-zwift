package org.cagnulen.qdomyoszwift;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import org.afferfree.client.AfferFree;

/** Resolve the owner before binding. An offline installed owner still has priority. */
public final class PelotonClassicProviders {
    private PelotonClassicProviders() {}

    public static final class Target {
        public final Intent intent;
        public final boolean permitted;
        Target(Intent intent, boolean permitted) {
            this.intent = intent;
            this.permitted = permitted;
        }
        public String key() { return intent.getComponent().flattenToString() + ":" + intent.getAction() + ":" + permitted; }
    }

    public static Target find(Context context) {
        Intent[] candidates = {
            AfferFree.intent(), AfferFree.usbIntent(),
            AfferFree.intent().setPackage("com.spop.poverlay")
        };
        for (Intent candidate : candidates) {
            ResolveInfo resolved = context.getPackageManager().resolveService(candidate, 0);
            if (resolved == null || resolved.serviceInfo == null || !resolved.serviceInfo.exported
                    || !resolved.serviceInfo.enabled) continue;
            String permission = "com.spop.poverlay".equals(candidate.getPackage())
                    ? "com.spop.poverlay.permission.AFFERFREE" : "org.afferfree.permission.BIKE";
            candidate.setComponent(new ComponentName(resolved.serviceInfo.packageName, resolved.serviceInfo.name));
            return new Target(candidate, context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED);
        }
        return null;
    }
}
