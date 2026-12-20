from pathlib import Path
import hashlib
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[2]
license_text = (root / 'licenses/AfferFree-MIT.txt').read_bytes()
assert hashlib.sha256(license_text).hexdigest() == 'd30ff84e984c0475ef46677163bc972ef858f137778e927429c225c540ff6102'
assert license_text == (root / 'src/android/assets/licenses/AfferFree.txt').read_bytes()
manifest = ET.parse(root / 'src/android/AndroidManifest.xml').getroot()
android = '{http://schemas.android.com/apk/res/android}'
service = [s for s in manifest.findall('application/service')
           if s.get(android + 'name') == 'org.afferfree.QzClassicSensorService']
assert len(service) == 1 and service[0].get(android + 'exported') == 'false'
permissions = {p.get(android + 'name') for p in manifest.findall('uses-permission')}
assert {'org.afferfree.permission.BIKE', 'com.spop.poverlay.permission.AFFERFREE'} <= permissions
assert 'com.spop.poverlay.permission.CONTROL_BIKE_RESISTANCE' not in permissions
assert 'public final class V1Session' in (root / 'src/android/src/org/afferfree/protocol/V1Session.java').read_text()
assert 'calibration(' not in (root / 'src/android/src/org/afferfree/protocol/V1Session.java').read_text()
print('MIT license byte-for-byte, private reader, read permissions and Classic-only scope verified')
