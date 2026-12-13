"""Inject a debug-only test entry point into the CI checkout, never production sources."""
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
entry_anchor = '    OAuthCallbackEventFilter oauthCallbackEventFilter;'
assert text.count(include_anchor) == 1
assert text.count(entry_anchor) == 1
assert "PelotonCadenceCi" not in text
text = text.replace(include_anchor, include_anchor + '\n#ifdef Q_OS_ANDROID\n#define QZ_PELOTON_REPLAY_SHA "' + sha + '"\n#include "../tst/Android/PelotonCadenceCi.h"\n#endif', 1)
text = text.replace(entry_anchor, '#ifdef Q_OS_ANDROID\n    if (PelotonCadenceCi::requested())\n        return PelotonCadenceCi::run();\n#endif\n\n' + entry_anchor, 1)
main.write_text(text)
java = src / "android/tests/support/java/org/cagnulen/qdomyoszwift/PelotonCadenceCi.java"
java.parent.mkdir(parents=True, exist_ok=True)
shutil.copyfile(test / "PelotonCadenceCi.java", java)
print("Prepared Android Peloton replay for " + sha)
