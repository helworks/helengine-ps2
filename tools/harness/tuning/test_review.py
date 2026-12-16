"""Synthetic timing and isolation checks independent of the PS2 executable."""
import unittest
from unittest.mock import Mock
from gs_prefix import Prefix
from timing import decode, samples, check_budget
import review


def stream():
    """<summary>Simulate cumulative 8x EE and GIF timing costs at native logging milestones.</summary>"""
    return [
        dict(phase='config',cpu=800,gpu=800,ee=[0]*3,gs=[0]*3),
        dict(phase='ee',cpu=800,gpu=800,ee=[1,4,0],gs=[0]*3),
        dict(phase='gs',cpu=800,gpu=800,ee=[1,4,0],gs=[1,9,2]),
        dict(phase='ee',cpu=800,gpu=800,ee=[2,8,1],gs=[1,9,2]),
        dict(phase='config',cpu=800,gpu=800,ee=[2,8,1],gs=[1,9,2]),
        dict(phase='gs',cpu=800,gpu=800,ee=[3,19,2],gs=[2,17,3]),
    ]


def prefix(tail):
    """<summary>Construct a memory-only trace fixture with an arbitrary post-VSync tail.</summary>"""
    path=Mock()
    path.read_bytes.return_value=b'{"event":"start"}\n{"event":"vsync","ticks":2}\n'+tail
    path.stat.return_value.st_size=len(path.read_bytes.return_value)
    return Prefix(path)


class TimingTests(unittest.TestCase):
    """<summary>Fail closed on lost milestones, misreported timing and trace loss.</summary>"""

    def test_residue(self):
        """<summary>EE carries fractions across blocks and may legitimately debit zero on one call.</summary>"""
        self.assertEqual(samples(stream(),800,800),stream())
        with self.assertRaisesRegex(ValueError,'EE cycle'):
            check_budget('ee',800,[1,4,1])

    def test_gif(self):
        """<summary>Positive transfers must retain a minimum one-tick deadline.</summary>"""
        check_budget('gs',8000,[3,3,3])
        with self.assertRaisesRegex(ValueError,'GIF DMA'):
            check_budget('gs',8000,[3,3,0])

    def test_clock_identity(self):
        """<summary>Reject a host running a different clock and a skipped milestone.</summary>"""
        with self.assertRaisesRegex(ValueError,'configuration'):
            samples(stream(),100,800)
        rows=stream()
        del rows[3]
        with self.assertRaisesRegex(ValueError,'skipped'):
            samples(rows,800,800)

    def test_baseline(self):
        """<summary>Verify exact 100 percent identity and strict integer fields.</summary>"""
        for kind in ['ee','gs']:
            check_budget(kind,100,[3,100,100])
            for row in [[3,100,99],[True,100,100]]:
                with self.assertRaises(ValueError):
                    check_budget(kind,100,row)

    def test_inactive(self):
        """<summary>A configuration line does not prove activity on either execution path.</summary>"""
        with self.assertRaisesRegex(ValueError,'inactive'):
            samples(stream()[:1],800,800)
        with self.assertRaisesRegex(ValueError,'duplicate'):
            decode('{"ee":1,"ee":2}')

    def test_tail(self):
        """<summary>Exclude incomplete future transfers without accepting native loss or an incomplete final VSync.</summary>"""
        tail=b'{"event":"transfer","command":'
        self.assertEqual(prefix(tail).Digest,prefix(b'').Digest)
        self.assertEqual(prefix(tail).Trailing,len(tail))
        for event in [b'{"event":"limit"}',b'{"event":"vsync",',b'{"event":"error"}',b'bad']:
            with self.assertRaises(ValueError):
                prefix(event)

    def test_wrong_boundary(self):
        """<summary>Reproduce the rejected one-field offset without starting a process.</summary>"""
        rt=dict(content='game.iso',emulator_pid=123,start_frozen=True,launch_id='guest')
        status=dict(runtime_instance=rt,frame=149,state='frozen')
        row=dict(method='status',response=status,startNs=0,endNs=1)
        item=dict(pid=123,launch='guest')
        with self.assertRaisesRegex(ValueError,'clock'):
            review.status(iter([row]),item,'game.iso',150)
        status['frame']=150
        self.assertEqual(review.status(iter([row]),item,'game.iso',150)['frame'],150)

    def test_wrong_read_hash(self):
        """<summary>Reject a frozen read if the stored bytes do not match the bridge receipt.</summary>"""
        data=bytes(range(64))
        area=dict(memory_type='ee',address=0x100000,length=64)
        boundary=dict(runtime_generation='g',clocks=[dict(domain='pcsx2.frame',value=100)])
        res=dict(boundary=boundary,consistency='frozen_boundary',state='frozen',
                 reads=[dict(**area,index=0,sha256=review.sha(data))])
        row=dict(method='read_memory_batch',response=res,startNs=0,endNs=1,params=dict(ranges=[area]))
        review.memory(iter([row]),dict(launch='g'),100,area['address'],data)
        with self.assertRaisesRegex(ValueError,'receipt'):
            review.memory(iter([row]),dict(launch='g'),100,area['address'],data[::-1])


if __name__=='__main__':
    unittest.main()
