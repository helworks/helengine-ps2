"""Check which C# edits may reuse a PS2 menu. Requires the retained Demo Disc pair."""
from pathlib import Path
import os
from tempfile import TemporaryDirectory
import unittest

from replay import checkpoint_eligible, edit, gameplay


class Eligibility(unittest.TestCase):
    def test_controls(self):
        with TemporaryDirectory(dir=os.environ['HELWORKS_SWEET_TEMP']) as folder:
            for name in ['A','B','position','gain-2','gain-4','gain-7','gain-9','gain-13','gain-17','minus','double']:
                src = edit(name,Path(folder))
                scene = src/'HarnessSceneComponent.cs'
                gain, = gameplay.GAIN.findall(scene.read_bytes())
                self.assertEqual(checkpoint_eligible(src,int(gain)),name not in ('minus','double','gain-17'),name)

    def test_other_source(self):
        with TemporaryDirectory(dir=os.environ['HELWORKS_SWEET_TEMP']) as folder:
            src = edit('B',Path(folder))
            self.assertFalse(checkpoint_eligible(src,3))
            (src/'Extra.cs').write_text('// another script')
            self.assertFalse(checkpoint_eligible(src,5))


if __name__=='__main__':
    unittest.main()
