"""Compile the production publication state with its native Swift regression tests."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
source = (root / 'src/ios/virtualbike_zwift.swift').read_text()
start = source.index('struct QZPeripheralPublication {')
end = source.index('// End QZPeripheralPublication', start)
with tempfile.TemporaryDirectory() as work:
    work = Path(work)
    (work / 'Publication.swift').write_text('import Foundation\n' + source[start:end])
    (work / 'main.swift').write_text((Path(__file__).parent / 'main.swift').read_text())
    subprocess.run(['swiftc', '-warnings-as-errors', str(work / 'Publication.swift'),
                    str(work / 'main.swift'), '-o', str(work / 'test')], check=True)
    subprocess.run([str(work / 'test')], check=True)
