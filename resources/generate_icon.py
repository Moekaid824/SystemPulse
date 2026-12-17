"""Build the app's ICO resource from a fixed pixel-grid glyph."""
from pathlib import Path
import struct
points=[(4,17),(10,17),(13,7),(18,25),(21,14),(23,17),(28,17)]
def pixel(x,y):
    if max(0,abs(x-16)-10)**2+max(0,abs(y-16)-10)**2>25:
        return (0,0,0,0)
    for (a,b),(c,d) in zip(points,points[1:]):
        u,v=c-a,d-b
        t=max(0,min(1,((x-a)*u+(y-b)*v)/(u*u+v*v)))
        if (x-a-u*t)**2+(y-b-v*t)**2<1.12**2:
            return (182,220,146,255)
    return (40,38,35,255)
sizes=[16,24,32,48,64,128]
header=struct.pack('<HHH',0,1,len(sizes))
payload=b''
for n in sizes:
    data=struct.pack('<IiiHHIIiiII',40,n,n*2,1,32,0,n*n*4,0,0,0,0)
    bitmap=bytearray()
    mask=bytearray()
    for y in reversed(range(n)):
        row=0
        stride=(n+31)//32*4
        for x in range(n):
            p=pixel((x+.5)*32/n,(y+.5)*32/n)
            bitmap.extend(p)
            if not p[3]: row|=1<<(stride*8-1-x)
        mask.extend(row.to_bytes(stride,'big'))
    data+=bitmap+mask
    header+=struct.pack('<BBBBHHII',n,n,0,0,1,32,len(data),6+16*len(sizes)+len(payload))
    payload+=data
Path(__file__).with_name('pulse.ico').write_bytes(header+payload)
