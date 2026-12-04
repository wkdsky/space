"""Create a GLB from the V2 bytes by replacing only its trailing embedded PNG."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

V2 = '4c42be6a2d4e74bd1c61a6c5d78149601861d8bc0c12bf4d49b99db1aa5ddb6f'

def digest(data):
    return hashlib.sha256(data).hexdigest()

def chunks(blob):
    magic, version, length, json_size, kind = struct.unpack_from('<4sIII4s', blob)
    assert (magic, version, length, kind) == (b'glTF', 2, len(blob), b'JSON')
    binary_size, kind = struct.unpack_from('<I4s',blob,20 + json_size)
    assert kind == b'BIN\x00' and 28 + json_size + binary_size == length
    return json.loads(blob[20:20 + json_size]), blob[28 + json_size:]

def patch(source, png_path, output):
    raw = source.read_bytes()
    assert digest(raw) == V2
    header, binary = chunks(raw)
    mat=header['materials'][0]['pbrMetallicRoughness']
    tex=header['textures'][mat['baseColorTexture']['index']]
    image=header['images'][tex['source']]
    view=header['bufferViews'][image['bufferView']]
    assert image['mimeType']=='image/png' and image['bufferView']==len(header['bufferViews'])-1
    start = view['byteOffset']
    png=png_path.read_bytes()
    assert png[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack_from('>II',png,16)==(2048,2048)
    assert len(binary) - start - view['byteLength'] in range(4)
    new_binary=binary[:start]+png
    new_binary+=b'\0'*(-len(new_binary)%4)
    view['byteLength']=len(png)
    header['buffers'][0]['byteLength']=len(new_binary)
    new_header=json.dumps(header,ensure_ascii=False,separators=(',',':')).encode()
    new_header+=b' '*(-len(new_header)%4)
    length=28+len(new_header)+len(new_binary)
    data=struct.pack('<4sIII4s',b'glTF',2,length,len(new_header),b'JSON')+new_header+struct.pack('<I4s',len(new_binary),b'BIN\0')+new_binary
    output.parent.mkdir(exist_ok=True,parents=True)
    output.write_bytes(data)
    print(f'{digest(data)}  {output}')
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('source','texture','destination'):parser.add_argument(name,type=Path)
    args=parser.parse_args()
    patch(args.source,args.texture,args.destination)
