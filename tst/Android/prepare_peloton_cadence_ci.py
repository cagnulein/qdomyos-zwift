"""Inject a debug-only, headless test entry point into the CI checkout."""
from copy import deepcopy
from pathlib import Path
import shutil
import subprocess
import xml.etree.ElementTree as ET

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
text = text.replace(entry_anchor, entry_anchor + '''
#ifdef Q_OS_ANDROID
    // Qt's Java loader has initialized JNI before invoking main. Do not construct
    // QApplication, load a platform style or start QML in this replay process.
    if (PelotonCadenceCi::requested()) {
        PelotonCadenceCi::report(QStringLiteral("NATIVE_ENTRY"));
        QCoreApplication replayApp(argc, argv);
        PelotonCadenceCi::report(QStringLiteral("CORE_READY"));
        return PelotonCadenceCi::run();
    }
#endif
''', 1)
main.write_text(text)

# Copy the real Qt loader metadata into a separate test Activity. Keep the Qt
# deployment placeholders in the main manifest so androiddeployqt resolves them.
# The ordinary CustomQtActivity and its style configuration are untouched.
manifest = src / "android/AndroidManifest.xml"
manifest_text = manifest.read_text()
android = "{http://schemas.android.com/apk/res/android}"
ET.register_namespace("android", "http://schemas.android.com/apk/res/android")
app = ET.fromstring(manifest_text).find("application")
original = next(a for a in app.findall("activity")
                if a.get(android + "name") == "org.cagnulen.qdomyoszwift.CustomQtActivity")
activity = ET.Element("activity", {
    android + "name": "org.cagnulen.qdomyoszwift.PelotonCadenceCiActivity",
    android + "exported": "true",
    android + "theme": "@android:style/Theme.Material.Light.NoActionBar",
})
for metadata in original.findall("meta-data"):
    name = metadata.get(android + "name", "")
    if not name.startswith("android.app."):
        continue
    item = deepcopy(metadata)
    if name == "android.app.extract_android_style":
        item.set(android + "value", "none")
    elif name == "android.app.auto_screen_scale_factor":
        item.set(android + "value", "false")
    activity.append(item)
assert any(m.get(android + "name") == "android.app.extract_android_style" for m in activity)
assert manifest_text.count("</application>") == 1
# Only this temporary CI checkout contains the extra Activity declaration.
manifest.write_text(manifest_text.replace("</application>", ET.tostring(activity, encoding="unicode") + "\n</application>", 1))

java_dir = src / "android/tests/support/java/org/cagnulen/qdomyoszwift"
java_dir.mkdir(parents=True, exist_ok=True)
for name in ("PelotonCadenceCi.java", "PelotonCadenceCiActivity.java"):
    shutil.copyfile(test / name, java_dir / name)
print("Prepared headless Android Peloton replay for " + sha)
