"""Stingray IdString64, MurmurHash64A seed zero."""
def hash64(text):
    data=text.encode('utf8') if isinstance(text,str) else bytes(text)
    mask=(1<<64)-1;m=0xC6A4A7935BD1E995;h=(len(data)*m)&mask
    end=len(data)//8*8
    for at in range(0,end,8):
        k=(int.from_bytes(data[at:at+8],'little')*m)&mask;k^=k>>47;k=(k*m)&mask
        h=((h^k)*m)&mask
    if end<len(data):h=((h^int.from_bytes(data[end:],'little'))*m)&mask
    h^=h>>47;h=(h*m)&mask;return h^(h>>47)
assert hash64('unit')==0xe0a48d0be9a7453f and hash64('material')==0xeac0b497876adedf
