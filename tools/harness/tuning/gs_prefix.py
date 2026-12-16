"""Expose only complete VSync intervals to the GS validator."""
from hashlib import sha256
from io import BytesIO
from types import SimpleNamespace

from timing import decode, require


class Prefix:
    """<summary>Preserve a raw trace and identify its independently verifiable VSync prefix.</summary>"""

    def __init__(self, path, through=None):
        """<summary>Reject loss and unexpected trailers even when the process ends after an earlier complete snapshot.</summary>"""
        require(path.stat().st_size<=512<<20,'oversize GS trace')
        data=path.read_bytes()
        require(b'{"event":"error"' not in data and b'{"event":"limit"' not in data,
                'native GS trace failure')
        last=data.rfind(b'\n{"event":"vsync",')
        end=data.find(b'\n',last+1)+1
        require(last>=0 and end>0,'missing or truncated final VSync')
        tail=data[end:]
        for line in tail.splitlines():
            require(any(line.startswith(event) for event in
                        [b'{"event":"tag",', b'{"event":"draw",', b'{"event":"transfer",', b'{"event":"end",']),
                    'unrecognized event after VSync')
        self.Data=data[:end]
        if through is not None:
            pos=0
            for line in BytesIO(self.Data):
                pos+=len(line)
                if line.startswith(b'{"event":"vsync",') and decode(line)['fields']==through:
                    self.Data=self.Data[:pos]
                    break
            else:
                raise ValueError('missing requested GS boundary')
        self.Trailing=len(tail)
        self.Digest=sha256(self.Data).hexdigest()

    def stat(self):
        """<summary>Return the prefix byte count for the standard validation limit.</summary>"""
        return SimpleNamespace(st_size=len(self.Data))

    def open(self, mode):
        """<summary>Supply a new in-memory cursor without changing original bytes.</summary>"""
        require(mode=='rb','read-only trace')
        return BytesIO(self.Data)
