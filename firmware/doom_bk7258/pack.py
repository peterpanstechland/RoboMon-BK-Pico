"""Extract only the supplied shareware IWAD, never run the DOS setup files."""
import hashlib, io, struct, sys, zipfile, zlib
from pathlib import Path
import lz4.block

def extract(zpath):
    zpath=Path(zpath)
    if hashlib.sha256(zpath.read_bytes()).hexdigest()!='cacf0142b31ca1af00796b4a0339e07992ac5f21bc3f81e7532fe1b5e1b486e6':
        raise ValueError('Expected the supplied doom19s.zip')
    with zipfile.ZipFile(zpath) as z:
        raw=z.read('DOOMS_19.1')+z.read('DOOMS_19.2')
    with zipfile.ZipFile(io.BytesIO(raw)) as sfx:
        wad=sfx.read('DOOM1.WAD')
    assert len(wad)==4196020 and zlib.crc32(wad)==0x162b696a
    return wad

def pack(wad):
    encoded=bytearray()
    decoded=bytearray()
    for offset in range(0,len(wad),32768):
        src=wad[offset:offset+32768]
        block=lz4.block.compress(src,mode='high_compression',compression=10,store_size=False)
        decoded.extend(lz4.block.decompress(block,uncompressed_size=len(src)))
        encoded.extend(struct.pack('<II',len(block),len(src)))
        encoded.extend(block)
        encoded.extend(b'\xff'*(-len(block)%4))
    assert wad==decoded
    blob=struct.pack('<4sIII',b'RB19',len(wad),zlib.crc32(wad),16+len(encoded))+encoded
    blob+=b'\xff'*(-len(blob)%4096)
    assert len(blob)<=0x3fa000
    print(len(wad),'->',len(blob),hashlib.sha256(blob).hexdigest())
    return blob
if __name__=='__main__':
    Path(sys.argv[2]).write_bytes(pack(extract(sys.argv[1])))
