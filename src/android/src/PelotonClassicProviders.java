package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.content.Intent;
import org.afferfree.client.AfferFreeProviders;

/** Reader-side discovery excludes QZ itself to prevent a provider/client loop. */
public final class PelotonClassicProviders {
    private PelotonClassicProviders() {}
    public static final class Target {
        public final Intent intent;
        public final boolean permitted;
        Target(AfferFreeProviders.Target target) { intent = target.intent; permitted = target.permitted; }
        public String key() { return intent.getComponent().flattenToString() + ":" + intent.getAction() + ":" + permitted; }
    }
    public static Target find(Context context) {
        AfferFreeProviders.Target target = AfferFreeProviders.externalOwner(context);
        return target == null ? null : new Target(target);
    }
}
