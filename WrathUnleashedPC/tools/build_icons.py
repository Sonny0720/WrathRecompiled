from pathlib import Path
import io,struct
from PIL import Image
root=Path(__file__).resolve().parents[1];art=Image.open(root/'assets/wrath-artwork.png').convert('RGBA')
sizes=(16,20,24,32,40,48,64,96,128,256);chunks=[]
for size in sizes:
    src=art
    out=io.BytesIO();src.resize((size,size),Image.Resampling.LANCZOS).save(out,format='PNG');chunks.append(out.getvalue())
header=struct.pack('<HHH',0,1,len(sizes));offset=6+16*len(sizes);entries=[]
for size,chunk in zip(sizes,chunks):
    entries.append(struct.pack('<BBBBHHII',size%256,size%256,0,0,1,32,len(chunk),offset));offset+=len(chunk)
(root/'assets/wrath.ico').write_bytes(header+b''.join(entries)+b''.join(chunks))
print('ICO sizes:',sizes,'; artwork:',art.size,'; artwork alpha:',art.getextrema()[3])
