"""Run without a stock file, network, compiler, or attached radio."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import sys
import unittest

import build
import package


class RejectInvalidInputs(unittest.TestCase):
    def test_wrong_dat_rejected_before_download(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            stock = root/'705J140.dat'
            for size in [64, package.SIZE]:
                with stock.open('wb') as f:
                    f.truncate(size)
                with patch.object(sys,'argv',['build.py',str(stock),'--out',str(root/'out')]), \
                     patch.object(build,'run') as cmd, patch.object(build,'get_inputs') as fetch:
                    with self.assertRaises(ValueError):
                        build.build()
                    fetch.assert_not_called()
                    cmd.assert_not_called()
                self.assertFalse((root/'out').exists())

    def test_corrupt_or_missing_cache(self):
        with TemporaryDirectory() as folder, patch.object(build.urllib.request,'urlopen') as network:
            root = Path(folder)
            with self.assertRaisesRegex(ValueError, 'Offline cache missing'):
                build.get_inputs(root,True)
            (root/(build.PATCH+'.xor.bin')).write_bytes(b'bad')
            with self.assertRaisesRegex(ValueError, 'SHA-256'):
                build.get_inputs(root,False)
            network.assert_not_called()

    def test_recovery_mismatch(self):
        with patch.object(package,'legacy',return_value=(None,None)), \
             patch.object(package,'launcher') as boot, TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'BIRESC.BIN').write_bytes(b'incompatible')
            with self.assertRaisesRegex(ValueError, 'BIRESC.BIN'):
                package.assemble(root,b'',b'')
            boot.assert_not_called()


if __name__ == '__main__':
    unittest.main()
