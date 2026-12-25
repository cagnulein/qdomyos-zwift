from pathlib import Path
import hashlib
import json
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[2]
license_text = (root / 'licenses/AfferFree-MIT.txt').read_bytes()
lock = json.loads((root / 'tools/afferfree/upstream.json').read_text())
assert hashlib.sha256(license_text).hexdigest() == lock['license_sha256']
assert license_text == (root / 'src/android/assets/licenses/AfferFree.txt').read_bytes()
manifest = ET.parse(root / 'src/android/AndroidManifest.xml').getroot()
android = '{http://schemas.android.com/apk/res/android}'
service = [s for s in manifest.findall('application/service')
           if s.get(android + 'name') == 'org.afferfree.QzClassicSensorService']
assert len(service) == 1 and service[0].get(android + 'exported') == 'false'
public = [s for s in manifest.findall('application/service')
          if s.get(android + 'name') == 'org.afferfree.QzAfferFreeService']
assert len(public) == 1 and public[0].get(android + 'exported') == 'true'
assert public[0].get(android + 'permission') == 'org.cagnulen.qdomyoszwift.permission.AFFERFREE'
assert [a.get(android + 'name') for a in public[0].findall('intent-filter/action')] == ['org.afferfree.client.EQUIPMENT']
normal = [p for p in manifest.findall('permission') if p.get(android + 'name') == public[0].get(android + 'permission')]
assert len(normal) == 1 and normal[0].get(android + 'protectionLevel') == 'normal'
permissions = {p.get(android + 'name') for p in manifest.findall('uses-permission')}
assert {'org.afferfree.permission.BIKE', 'com.spop.poverlay.permission.AFFERFREE'} <= permissions
assert 'com.spop.poverlay.permission.CONTROL_BIKE_RESISTANCE' not in permissions
assert 'public final class V1Session' in (root / 'src/android/src/org/afferfree/protocol/V1Session.java').read_text()
assert 'calibration(' not in (root / 'src/android/src/org/afferfree/protocol/V1Session.java').read_text()
print('MIT license byte-for-byte, private reader, shared AIDL provider, read permissions and Classic-only scope verified')
