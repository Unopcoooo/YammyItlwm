from pathlib import Path
import re,struct,subprocess,tempfile
source=(Path(__file__).resolve().parents[2]/'tools/native-shared-data-capture.m').read_text()
filter=re.search(r'file.fileSystemRepresentation,"([^"]+)"',source).group(1)
# Exercise the actual BPF with radiotap captures, including the transmitted plain-data type.
frames=[bytes([fc,0])+bytes(78) for fc in (0xd0,0x08,0x88,0x80,0xb4)]
header=struct.pack('<IHHIIII',0xa1b2c3d4,2,4,0,0,2048,127)
def packets(raw):
    at=24;out=[]
    while at<len(raw):
        n=struct.unpack_from('<IIII',raw,at)[2];at+=16
        out.append(raw[at+8:at+n]);at+=n
    return out
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'input.pcap';dst=Path(tmp)/'output.pcap'
    raw=header
    for i,f in enumerate(frames):
        p=bytes([0,0,8,0,0,0,0,0])+f
        raw+=struct.pack('<IIII',i+1,0,len(p),len(p))+p
    src.write_bytes(raw)
    subprocess.run(['/usr/sbin/tcpdump','-r',str(src),'-w',str(dst),filter],check=True,capture_output=True)
    assert packets(dst.read_bytes())==frames[:3]
print('PASS actual radiotap BPF captures action/plain/QoS data and excludes beacon/control')
