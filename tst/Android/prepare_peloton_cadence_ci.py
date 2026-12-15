"""Inject a debug-only, normal-Activity replay hook into the CI checkout."""
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[2]
src = root / "src"
test = root / "tst" / "Android"
sha = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
main = src / "main.cpp"
text = main.read_text()
include_anchor = '#include "authutils.h"'
entry_anchor = 'int main(int argc, char *argv[]) {'
assert text.count(include_anchor) == 1
assert text.count(entry_anchor) == 1
assert "PelotonCadenceCi" not in text
text = text.replace(include_anchor, include_anchor + '\n#ifdef Q_OS_ANDROID\n#define QZ_PELOTON_REPLAY_SHA "' + sha + '"\n#include "../tst/Android/PelotonCadenceCi.h"\n#endif', 1)
# Run replay unconditionally in this CI-only, instrumented APK. This bypasses
# intent/debuggable detection and all normal QZ startup and permissions.
startup_anchor = "    OAuthCallbackEventFilter oauthCallbackEventFilter;"
assert text.count(startup_anchor) == 1
text = text.replace(startup_anchor, '''#ifdef Q_OS_ANDROID
    {
        PelotonCadenceCi::report(QStringLiteral("NATIVE_ENTRY"));
        PelotonCadenceCi::report(QStringLiteral("CORE_READY"));
        QTimer::singleShot(0, app.data(), [] {
            PelotonCadenceCi::run();
            QCoreApplication::quit();
        });
        return app->exec();
    }
#endif
''' + startup_anchor, 1)
main.write_text(text)

# CustomQtActivity initializes Health Connect immediately after super.onCreate,
# potentially showing a permission activity before the Qt replay can start.
# This checkout exists only for the diagnostic APK, so bypass that initialization.
activity = src / "android/src/CustomQtActivity.java"
activity_text = activity.read_text()
health_init = "        HealthConnectHelper.initialize(this);"
assert activity_text.count(health_init) == 1
activity.write_text(activity_text.replace(
    health_init, "        // Health Connect disabled in Peloton replay CI APK.", 1))
java_dir = src / "android/tests/support/java/org/cagnulen/qdomyoszwift"
java_dir.mkdir(parents=True, exist_ok=True)
shutil.copyfile(test / "PelotonCadenceCi.java", java_dir / "PelotonCadenceCi.java")
print("Prepared normal Android Peloton replay for " + sha)

# The emulator Qt package lacks ExtractStyle.extractNativeChunkInfo20.
# Disable style extraction only in the temporary replay APK; keep CustomQtActivity.
manifest = src / "android/AndroidManifest.xml"
manifest_text = manifest.read_text()
style = 'android:name="android.app.extract_android_style" android:value="default"'
assert manifest_text.count(style) == 1
manifest.write_text(manifest_text.replace(style, style.replace('"default"', '"none"'), 1))
