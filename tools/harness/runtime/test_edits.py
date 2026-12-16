"""Exercise permission boundaries for the PlayStation 2 replay shortcut."""
import unittest
from edits import changes,fingerprint


class DiscTests(unittest.TestCase):
    def setUp(self):
        self.data = bytearray(0x2900)
        self.addr = 0x100000
        self.offset = 0x2500
        self.ranges = [(self.offset,self.addr+16,320)]

    def test_granularity(self):
        new = self.data.copy()
        new[self.offset+1:self.offset+5] = b'abcd'
        new[self.offset+12] = 1
        self.assertEqual(fingerprint(new,self.ranges),fingerprint(self.data,self.ranges))
        self.assertEqual(changes(self.data,new,self.ranges),[
            (self.addr+16,bytes(8),b'\0abcd\0\0\0'),(self.addr+28,bytes(4),b'\1\0\0\0')])

    def test_limits(self):
        for idx in (0,self.offset-1,self.offset+320,len(self.data)-1):
            new = self.data.copy()
            new[idx] ^= 1
            self.assertNotEqual(fingerprint(new,self.ranges),fingerprint(self.data,self.ranges))
            self.assertIsNone(changes(self.data,new,self.ranges))
        self.assertIsNone(changes(self.data,self.data[:-4],self.ranges))
        new = self.data.copy()
        new[self.offset:self.offset+256] = b'x'*256
        self.assertEqual(len(changes(self.data,new,self.ranges)[0][1]),256)
        new[self.offset+256] = 3
        self.assertIsNone(changes(self.data,new,self.ranges))

    def test_second_range(self):
        options = self.ranges+[(0x2800,0x200000,4)]
        new = self.data.copy()
        new[0x2800] = 5
        self.assertEqual(changes(self.data,new,options),[(0x200000,bytes(4),bytes([5,0,0,0]))])
        self.assertIsNone(changes(self.data,new,self.ranges))


if __name__=='__main__':
    unittest.main()
