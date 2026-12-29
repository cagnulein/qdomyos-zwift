"""Execute the actual iOS cached-sensor creation block against counted fake controllers."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
source = (root / 'src/devices/bluetooth.cpp').read_text()
method = source.index('void bluetooth::connectedAndDiscovered()')
start = source.index('#ifdef Q_OS_IOS', source.index('if (this->device() != nullptr)', method))
end = source.index('#endif', start)
block = source[start + len('#ifdef Q_OS_IOS'):end]
assert 'ios_cache_heart_device' in block and 'heartRateBelt->deviceDiscovered(bt)' in block
with tempfile.TemporaryDirectory() as work:
    work = Path(work)
    (work / 'cached_hr_block.inc').write_text(block)
    subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-g', '-I' + str(work),
                    str(Path(__file__).parent / 'cached_hr.cpp'), '-o', str(work / 'test')], check=True)
    subprocess.run([str(work / 'test')], check=True)
