import struct, zlib, sys
src, dst = sys.argv[1], sys.argv[2]
d = open(src,'rb').read()
i=0; parts=[]
while len(parts)<4:
    while d[i:i+1].isspace(): i+=1
    if d[i:i+1]==b'#':
        while d[i:i+1]!=b'\n': i+=1
        continue
    j=i
    while not d[j:j+1].isspace(): j+=1
    parts.append(d[i:j]); i=j
i+=1
w,h=int(parts[1]),int(parts[2]); px=d[i:i+w*h*3]
rows=b''.join(b'\x00'+px[y*w*3:(y+1)*w*3] for y in range(h))
def chunk(t,b): return struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b)&0xffffffff)
open(dst,'wb').write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(rows,6))+chunk(b'IEND',b''))
print('wrote',dst,w,h)
