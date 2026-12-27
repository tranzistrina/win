"""Generate private C arrays from a locally built third-party EXE and old
project-owned fixtures. Do not commit generated upstream_exe.h."""
from pathlib import Path
import argparse
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("exe",type=Path)
parser.add_argument("fixtures",type=Path)
parser.add_argument("output",type=Path)
args=parser.parse_args()
def header(name,filename):
    data=filename.read_bytes()
    if len(data)>65536: raise ValueError("fixture too large")
    return "static const unsigned char "+name+"[]={\n"+''.join(
        ','.join('0x%02x'%i for i in data[j:j+16])+',\n' for j in range(0,len(data),16))+'};\n'
args.output.mkdir(exist_ok=True,parents=True)
(args.output/'upstream_exe.h').write_text(header('upstream_exe',args.exe))
(args.output/'legacy_exes.h').write_text(header('bits_exe',args.fixtures/'BITS.EXE')+
                                          header('deci_exe',args.fixtures/'DECI.EXE'))
