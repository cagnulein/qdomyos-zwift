"""Guard Qt6-only wiring against regressions from future master merges.

The runtime startup and C++ device tests are separate, on the MSVC runner.
These source checks intentionally catch double engine loads and old JNI types
before compiling the Windows job (where Android-specific code is invisible).
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]

def source(path):
    return (ROOT / path).read_text(encoding='utf-8')

class Qt6AlignmentContract(unittest.TestCase):
    def test_single_qml_load_after_context_injection(self):
        main = source('src/main.cpp')
        home = source('src/homeform.cpp')
        self.assertNotRegex(main, r'\bengine\.load\(url\)')
        self.assertEqual(len(re.findall(r'engine->load\(url\)', home)), 1)
        qml_load = home.index('engine->load(url)')
        for name in ('rootItem', 'pathController', 'fileSearcher'):
            self.assertLess(home.index('QStringLiteral("' + name + '")'), qml_load)
        self.assertLess(main.index('engine.setInitialProperties(properties)'), main.index('new homeform(&engine, &bl)'))
        self.assertGreater(main.index('rememberDesktopWindow(window, windowState)'), main.index('new homeform(&engine, &bl)'))

    def test_removed_qt5_jni_types_not_reintroduced(self):
        old = re.compile(r'\bQAndroidJni(?:Object|Environment)\b|\bQtAndroid::(?:androidContext|androidSdkVersion|checkPermission|PermissionResult)\b|#include\s*<QtAndroid>')
        for path in (ROOT / 'src').rglob('*'):
            if path.suffix not in ('.cpp', '.h'):
                continue
            if path.is_file():
                self.assertIsNone(old.search(path.read_text(encoding='utf-8', errors='replace')), str(path))

    def test_home_effects_use_qt6(self):
        home = source('src/Home.qml')
        self.assertIn('import QtQuick.Effects', home)
        self.assertNotRegex(home, r'\blayer\.effect\s*:\s*(ColorOverlay|DropShadow)\b')
        self.assertIn('import "TileLayout.js" as TileLayout', home)

    def test_qmake_speech_module_has_feature_define(self):
        self.assertIn('qtHaveModule(texttospeech): DEFINES += HAVE_TEXTTOSPEECH', source('src/qdomyos-zwift.pri'))
        self.assertIn('void speak(const QString &text);\n#ifdef HAVE_TEXTTOSPEECH', source('src/homeform.h'))

if __name__ == '__main__':
    unittest.main()
