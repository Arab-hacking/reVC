"""Индексы по libblackrussia-client.so: функции (.eh_frame), PLT-имена, dynsym, xref (adrp-пары, BL/B)."""
import struct, os, pickle, bisect
import numpy as np
import os
LIB = os.environ.get('BR_LIB')
if not LIB:
    raise RuntimeError('Set BR_LIB to the matching libblackrussia-client.so before importing elfidx')
CACHE = os.environ.get('BR_CACHE', os.path.join(os.path.dirname(__file__), '.cache', 'idx.pkl'))
D = open(LIB, 'rb').read()
TEXT = (0xa6f7d0, 0xa6f7d0 + 0x14cce80)
PLT = (0x1f3c650, 0x1f3c650 + 0x9990)

def v2o(v):
    if v >= 0x2082d40: return v - 0x8000
    if v >= 0x1f4a000: return v - 0x4000
    return v
def rd(v, n): o = v2o(v); return D[o:o+n]
def u32(v): return struct.unpack('<I', rd(v, 4))[0]
def u64(v): return struct.unpack('<Q', rd(v, 8))[0]
def cstr(v, mx=256):
    b = rd(v, mx); i = b.find(b'\0'); return b[:i if i >= 0 else mx].decode('latin-1')

def _sections():
    shoff, = struct.unpack_from('<Q', D, 0x28); es, n, si = struct.unpack_from('<HHH', D, 0x3a)
    S = [struct.unpack_from('<IIQQQQIIQQ', D, shoff + i*es) for i in range(n)]
    so = S[si][4]; out = {}
    for s in S:
        nm = D[so+s[0]:D.index(b'\0', so+s[0])].decode(); out[nm] = s
    return out
SEC = _sections()

def _read_uleb(b, o):
    r = s = 0
    while True:
        c = b[o]; o += 1; r |= (c & 0x7f) << s; s += 7
        if not c & 0x80: return r, o

def build():
    idx = {}
    # dynsym
    ds = SEC['.dynsym']; dstr = SEC['.dynstr'][4]
    syms = []
    for i in range(ds[5] // 24):
        nm, info, oth, shn, val, sz = struct.unpack_from('<IBBHQQ', D, ds[4] + i*24)
        syms.append((D[dstr+nm:D.index(b'\0', dstr+nm)].decode('latin-1'), val, sz, info))
    idx['dynsym'] = syms
    # plt: rela.plt -> got slot -> name ; stubs decode adrp/ldr
    rp = SEC['.rela.plt']; got2name = {}
    for i in range(rp[5] // 24):
        off, info, add = struct.unpack_from('<QQq', D, rp[4] + i*24)
        got2name[off] = syms[info >> 32][0]
    plt = {}
    for a in range(PLT[0] + 32, PLT[1], 16):
        w0, w1 = struct.unpack('<II', rd(a, 8))
        if (w0 & 0x9f000000) == 0x90000000 and (w1 & 0xffc00000) == 0xf9400000:
            imm = ((w0 >> 29) & 3) | (((w0 >> 5) & 0x7ffff) << 2)
            if imm & (1 << 20): imm -= 1 << 21
            page = (a & ~0xfff) + (imm << 12); slot = page + ((w1 >> 10) & 0xfff) * 8
            plt[a] = got2name.get(slot, 'got_%x' % slot)
    idx['plt'] = plt
    # functions from .eh_frame_hdr
    h = SEC['.eh_frame_hdr']; ho = h[4]; hv = h[3]
    ver, enc_ptr, enc_cnt, enc_tab = D[ho:ho+4]
    assert enc_tab == 0x3b, hex(enc_tab)  # datarel sdata4
    o = ho + 4 + 4  # eh_frame_ptr (sdata4 pcrel)
    cnt, = struct.unpack_from('<I', D, o); o += 4
    funcs = []
    ef = SEC['.eh_frame']
    for i in range(cnt):
        loc, fde = struct.unpack_from('<ii', D, o + i*8)
        start = hv + loc; fdev = hv + fde
        fo = v2o(fdev)
        ln, cie_ptr = struct.unpack_from('<Ii', D, fo)
        # assume CIE augmentation 'zR' with pcrel sdata4: pc_begin at fo+8, range at fo+12
        pcb, rng = struct.unpack_from('<iI', D, fo + 8)
        funcs.append((start, rng))
    funcs.sort()
    idx['funcs'] = funcs
    # xrefs over .text
    t0, t1 = TEXT
    W = np.frombuffer(D, np.uint32, (t1 - t0) // 4, t0).astype(np.int64)
    A = t0 + 4*np.arange(len(W), dtype=np.int64)
    # BL / B
    isbl = (W & 0xFC000000) == 0x94000000; isb = (W & 0xFC000000) == 0x14000000
    imm26 = W & 0x3ffffff; imm26 = np.where(imm26 & 0x2000000, imm26 - 0x4000000, imm26)
    tgt = A + imm26*4
    bl = {}
    for a, t in zip(A[isbl], tgt[isbl]): bl.setdefault(int(t), []).append(int(a))
    bb = {}
    for a, t in zip(A[isb], tgt[isb]): bb.setdefault(int(t), []).append(int(a))
    idx['bl'] = bl; idx['b'] = bb
    # ADRP pairs
    isadrp = (W & 0x9F000000) == 0x90000000
    immlo = (W >> 29) & 3; immhi = (W >> 5) & 0x7ffff
    imm = (immhi << 2) | immlo; imm = np.where(imm & (1 << 20), imm - (1 << 21), imm)
    page = (A & ~0xfff) + (imm << 12); rdreg = W & 31
    refs = {}
    ia = np.nonzero(isadrp)[0]
    for k in range(1, 9):
        j = ia + k; j = j[j < len(W)]; i = j - k
        w = W[j]; rn = (w >> 5) & 31
        same = rn == rdreg[i]
        # add imm (64-bit)
        m_add = same & ((w & 0xFF800000) == 0x91000000)
        sh = (w >> 22) & 1; im12 = (w >> 10) & 0xfff
        off_add = np.where(sh == 1, im12 << 12, im12)
        # ldr/str unsigned imm (any size)
        m_ls = same & ((w & 0x3B000000) == 0x39000000)
        size = (w >> 30) & 3; vbit = (w >> 26) & 1; opc = (w >> 22) & 3
        scale = np.where((vbit == 1) & (opc >= 2), 4, size)
        off_ls = im12 << scale
        for m, off in ((m_add, off_add), (m_ls, off_ls)):
            sel = np.nonzero(m)[0]
            for s in sel:
                t = int(page[i[s]] + off[s]); refs.setdefault(t, set()).add(int(A[i[s]]))
    idx['refs'] = {k: sorted(v) for k, v in refs.items()}
    os.makedirs(os.path.dirname(CACHE) or '.', exist_ok=True)
    with open(CACHE, 'wb') as cache_file:
        pickle.dump(idx, cache_file)
    return idx

IDX = pickle.load(open(CACHE, 'rb')) if os.path.exists(CACHE) else None
def load():
    global IDX, _FS
    if IDX is None: IDX = build()
    _FS = [f[0] for f in IDX['funcs']]
    return IDX
def func_of(a):
    i = bisect.bisect_right(_FS, a) - 1
    if i >= 0:
        s, n = IDX['funcs'][i]
        if s <= a < s + n: return s, n
    return None
def find_bytes(b):
    out = []; o = D.find(b)
    while o >= 0: out.append(o); o = D.find(b, o + 1)
    return out

_RELA = None
def rela():
    """vaddr -> (type, addend or symname)"""
    global _RELA
    if _RELA is None:
        cp = CACHE.replace('idx.pkl', 'rela.pkl')
        if os.path.exists(cp): _RELA = pickle.load(open(cp, 'rb'))
        else:
            s = SEC['.rela.dyn']; arr = np.frombuffer(D, np.uint64, s[5] // 8, s[4]).reshape(-1, 3)
            syms = load()['dynsym']; _RELA = {}
            for off, info, add in arr.tolist():
                t = info & 0xffffffff; si = info >> 32
                add = add - (1 << 64) if add >= 1 << 63 else add
                _RELA[off] = (t, add if t == 0x403 else (syms[si][0], add))
            pickle.dump(_RELA, open(cp, 'wb'))
    return _RELA
def ptr(v):
    r = rela().get(v)
    if r and r[0] == 0x403: return r[1]
    if r: return r[1]
    return u64(v)
