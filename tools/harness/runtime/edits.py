"""Check every byte outside the approved EE function and gain constant before replay."""
from hashlib import sha256
import struct


def locate(disc,data,ranges):
    """Translate linked EE symbols to ISO byte offsets inside the exact executable."""
    from importlib.util import module_from_spec,spec_from_file_location
    from pathlib import Path
    spec=spec_from_file_location('ps2_disc',Path(__file__).resolve().parents[1]/'disc/package.py')
    package=module_from_spec(spec)
    spec.loader.exec_module(package)
    area=package.extent(disc,package.inspect(disc)[package.BOOT])
    if data!=disc[area.start:area.stop] or data[:7]!=bytes.fromhex('7f454c46010101'):
        raise ValueError('not the reviewed PS2 binary')
    offset=struct.unpack_from('<I',data,28)[0]
    stride,count=struct.unpack_from('<HH',data,42)
    if stride!=32 or not 52<=offset<offset+count*stride<=len(data):
        raise ValueError('invalid ELF program headers')
    parts=[]
    for i in range(count):
        kind,pos,ram,physical,n,mem,flags,align=struct.unpack_from('<8I',data,offset+i*stride)
        if kind!=1 or n==0:
            continue
        if mem<n or pos+n>len(data) or ram+mem>0x02000000:
            raise ValueError('invalid loadable segment')
        parts.append((area.start+pos,ram,n,flags))
    selected=[]
    for addr,length,executable in ranges:
        if addr%4 or length%4 or length<=0:
            raise ValueError('invalid symbol range')
        pos,=[base+addr-ram for base,ram,n,flags in parts
              if ram<=addr<addr+length<=ram+n and (not executable or flags&1)]
        selected.append((pos,addr,length))
    return sorted(selected)


def fingerprint(data,locations):
    """Hash all image bytes with just the reviewed mutable words set to zero."""
    masked = bytearray(data)
    for pos,_,length in locations:
        masked[pos:pos+length] = bytes(length)
    return sha256(masked).hexdigest()


def changes(source,target,locations):
    """Group up to 256 bytes of whole EE words. Other changes need a fresh boot."""
    if len(source)!=len(target):
        return None
    cursor = total = 0
    edits = []
    for pos,ram,length in locations:
        if pos<cursor or source[cursor:pos]!=target[cursor:pos]:
            return None
        for i in range(0,length,4):
            a,b = source[pos+i:pos+i+4],target[pos+i:pos+i+4]
            if a!=b:
                total += 4
                if total>256:
                    return None
                if edits and edits[-1][0]+len(edits[-1][1])==ram+i:
                    addr,x,y = edits.pop()
                    edits.append((addr,x+a,y+b))
                else:
                    edits.append((ram+i,a,b))
        cursor = pos+length
    return edits if source[cursor:]==target[cursor:] else None
