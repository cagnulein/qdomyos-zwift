package org.cagnulen.qdomyoszwift;

import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.content.pm.ServiceInfo;
import org.afferfree.client.AfferFree;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.RuntimeEnvironment;
import org.robolectric.annotation.Config;
import static org.robolectric.Shadows.shadowOf;
import static org.junit.Assert.*;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, sdk = 28)
public class PelotonClassicProvidersTest {
    static void install(Context context, String pkg, String action) {
        ResolveInfo result = new ResolveInfo();
        result.serviceInfo = new ServiceInfo();
        result.serviceInfo.packageName = pkg;
        result.serviceInfo.name = pkg + ".Equipment";
        result.serviceInfo.exported = true;
        result.serviceInfo.enabled = true;
        shadowOf(context.getPackageManager()).addResolveInfoForIntent(new Intent(action).setPackage(pkg), result);
    }
    static Context permissions(boolean granted) {
        return new ContextWrapper(RuntimeEnvironment.getApplication()) {
            @Override public int checkSelfPermission(String name) {
                return granted ? PackageManager.PERMISSION_GRANTED : PackageManager.PERMISSION_DENIED;
            }
        };
    }
    @Test public void prefersStandaloneEquipmentThenStandaloneUsbThenSharedProvider() {
        Context context = permissions(true);
        install(context, "com.spop.poverlay", AfferFree.ACTION_EQUIPMENT);
        assertEquals("com.spop.poverlay", PelotonClassicProviders.find(context).intent.getComponent().getPackageName());
        install(context, "org.afferfree", AfferFree.ACTION_USB);
        assertEquals(AfferFree.ACTION_USB, PelotonClassicProviders.find(context).intent.getAction());
        install(context, "org.afferfree", AfferFree.ACTION_EQUIPMENT);
        assertEquals("org.afferfree", PelotonClassicProviders.find(context).intent.getComponent().getPackageName());
        assertEquals(AfferFree.ACTION_EQUIPMENT, PelotonClassicProviders.find(context).intent.getAction());
    }
    @Test public void resolvedExplicitlyEnabledComponentWinsEvenWhenManifestDefaultIsDisabled() {
        Context context = permissions(true);
        ResolveInfo result = new ResolveInfo(); result.serviceInfo = new ServiceInfo();
        result.serviceInfo.packageName = "org.afferfree"; result.serviceInfo.name = "org.afferfree.Equipment";
        result.serviceInfo.exported = true; result.serviceInfo.enabled = false;
        // A resolver result after an explicit enable override, as exercised on real Android by the handoff test.
        shadowOf(context.getPackageManager()).addResolveInfoForIntent(AfferFree.intent(), result);
        context.getPackageManager().setComponentEnabledSetting(
                new android.content.ComponentName("org.afferfree", "org.afferfree.Equipment"),
                PackageManager.COMPONENT_ENABLED_STATE_ENABLED, PackageManager.DONT_KILL_APP);
        assertEquals("org.afferfree", PelotonClassicProviders.find(context).intent.getComponent().getPackageName());
    }
    @Test public void deniedPreferredProviderStillOwnsHardware() {
        Context context = permissions(false);
        install(context, "org.afferfree", AfferFree.ACTION_EQUIPMENT);
        install(context, "com.spop.poverlay", AfferFree.ACTION_EQUIPMENT);
        PelotonClassicProviders.Target selected = PelotonClassicProviders.find(context);
        assertFalse(selected.permitted);
        assertEquals("org.afferfree", selected.intent.getComponent().getPackageName());
    }
    @Test public void noProviderDoesNotInventOne() { assertNull(PelotonClassicProviders.find(permissions(true))); }
    @Test public void optInDiscoveryFindsQzButReaderNeverDiscoversItself() {
        Context context = permissions(true);
        install(context, "org.cagnulen.qdomyoszwift", AfferFree.ACTION_EQUIPMENT);
        assertEquals("org.cagnulen.qdomyoszwift", org.afferfree.client.AfferFreeProviders.findEquipment(context).getPackage());
        assertNull(PelotonClassicProviders.find(context));
        install(context, "com.spop.poverlay", AfferFree.ACTION_EQUIPMENT);
        assertEquals("com.spop.poverlay", org.afferfree.client.AfferFreeProviders.findEquipment(context).getPackage());
        install(context, "org.afferfree", AfferFree.ACTION_EQUIPMENT);
        assertEquals("org.afferfree", org.afferfree.client.AfferFreeProviders.findEquipment(context).getPackage());
    }
    @Test public void inaccessiblePreferredProviderDoesNotFallThroughToQz() {
        Context context = permissions(false);
        install(context, "org.afferfree", AfferFree.ACTION_EQUIPMENT);
        install(context, "org.cagnulen.qdomyoszwift", AfferFree.ACTION_EQUIPMENT);
        assertNull(org.afferfree.client.AfferFreeProviders.findEquipment(context));
        assertNotNull(org.afferfree.client.AfferFreeProviders.externalOwner(context));
    }
}
