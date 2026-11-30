"""python3 emu_shader.py bits|dump <flags_hex>... — эмуляция сборщика убершейдера BR (0x156e358 VS → 0x156f304 FS)"""
import sys, re, struct, emu, elfidx as E
from unicorn.arm64_const import *
VSBUF, FSBUF = 0x34dc820, 0x34de820
def mk():
    em = emu.Emu()
    def strcat_chk():
        d, s = em._x(0), em._x(1); a = em.cstr(d, 0x2000); b = em.cstr(s, 0x2000)
        em.w(d + len(a), b + b'\0'); return d
    def strcpy():
        d, s = em._x(0), em._x(1); em.w(d, em.cstr(s, 0x2000) + b'\0'); return d
    em.stubs.update({'__strcat_chk': strcat_chk, 'strcat': strcat_chk, 'strcpy': strcpy, '__strcpy_chk': strcpy})
    return em
def fmt_s(em):   # 0x1571cf8(dst, ?, ?, ?, src) == snprintf(dst, 0x1000, "%s", src)
    d, s = em._x(0), em._x(4); em.w(d, em.cstr(s, 0x1000) + b'\0'); return d
def build(em, flags, gles=True):
    em.w(0x34d4810, struct.pack('<Q', 0x4370b8 if gles else 0x418f8d))
    em.w(VSBUF, b'\0' * 0x2000); em.w(FSBUF, b'\0' * 0x2000)
    em.call(0x156e358, flags, skip=[(0x1571cf8, fmt_s), 0xc57f78, 0x1566430], count=20_000_000)
    return em.cstr(VSBUF, 0x2000).decode('latin1'), em.cstr(FSBUF, 0x2000).decode('latin1')
def used_bits():
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
    bits = {}
    for fa, fn in ((0x156e358, 'VS'), (0x156f304, 'FS')):
        sz = E.func_of(fa)[1]
        for i in md.disasm(E.rd(fa, sz), fa):
            if i.mnemonic in ('tbz', 'tbnz') and 'w19' in i.op_str:
                b = int(i.op_str.split('#')[1].split(',')[0], 0); bits.setdefault(b, set()).add(fn)
            if i.mnemonic == 'tst' and 'w19' in i.op_str and '#' in i.op_str:
                m = int(i.op_str.split('#')[1], 0)
                for b in range(32):
                    if m >> b & 1: bits.setdefault(b, set()).add(fn)
    return bits
if __name__ == '__main__':
    em = mk()
    if sys.argv[1] == 'bits':
        print({k: sorted(v) for k, v in sorted(used_bits().items())})
    else:
        for f in sys.argv[2:]:
            vs, fs = build(em, int(f, 16))
            print('//==== flags 0x%s VS (%d)\n%s\n//==== FS (%d)\n%s' % (f, len(vs), vs, len(fs), fs))
