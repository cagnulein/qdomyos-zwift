// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a; see assets/licenses/AfferFree.txt.
package org.afferfree.client;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;

/** Opt-in equipment discovery. Existing package-scoped AfferFree intents are unchanged. */
public final class AfferFreeProviders {
    private AfferFreeProviders() {}
    public static final String QZ_PACKAGE = "org.cagnulen.qdomyoszwift";
    public static final String QZ_READ_PERMISSION = QZ_PACKAGE + ".permission.AFFERFREE";
    public static final String QZ_NATIVE = "qz_native";

    public static final class Target {
        public final Intent intent;
        public final boolean permitted;
        private Target(Intent intent, boolean permitted) {
            this.intent = intent;
            this.permitted = permitted;
        }
        public String key() { return intent.getComponent().flattenToString() + ":" + intent.getAction() + ":" + permitted; }
    }

    /** Null if the preferred provider is absent or its read permission has not been granted. */
    public static Intent findEquipment(Context context) {
        Target target = resolve(context, true);
        return target != null && target.permitted ? target.intent : null;
    }

    /** Hardware readers must also yield to a permission-blocked installed external owner. */
    public static Target externalOwner(Context context) { return resolve(context, false); }

    private static Target resolve(Context context, boolean includeQz) {
        Intent[] candidates = {
            AfferFree.intent(), AfferFree.usbIntent(),
            AfferFree.intent().setPackage("com.spop.poverlay"),
            AfferFree.intent().setPackage(QZ_PACKAGE)
        };
        int count = includeQz ? candidates.length : candidates.length - 1;
        for (int i = 0; i < count; i++) {
            Intent candidate = candidates[i];
            ResolveInfo info = context.getPackageManager().resolveService(candidate, 0);
            // resolveService(flags=0) already applies enabled-state overrides. serviceInfo.enabled
            // is only the manifest default and can remain false after pm/component enable.
            if (info == null || info.serviceInfo == null || !info.serviceInfo.exported) continue;
            String pkg = candidate.getPackage();
            String permission = QZ_PACKAGE.equals(pkg) ? QZ_READ_PERMISSION
                    : "com.spop.poverlay".equals(pkg) ? "com.spop.poverlay.permission.AFFERFREE"
                    : "org.afferfree.permission.BIKE";
            candidate.setComponent(new ComponentName(info.serviceInfo.packageName, info.serviceInfo.name));
            return new Target(candidate, context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED);
        }
        return null;
    }
}
