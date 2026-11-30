"""Мини-эмулятор libblackrussia-client.so (Unicorn, ARM64) для снятия XOR-строк.
Отображает PT_LOAD по vaddr, применяет R_AARCH64_RELATIVE/GLOB_DAT/ABS64(→заглушки),
перехватывает переходы в PLT и выполняет их на Python.
API: em = Emu(); em.call(addr, *args) -> x0; em.cstr(addr); em.estr(addr) (eastl::string)."""
import struct
from unicorn import *
from unicorn.arm64_const import *
import elfidx as E

PAGE = 0x1000
def al(x): return x & ~(PAGE - 1)
def au(x): return (x + PAGE - 1) & ~(PAGE - 1)

class Emu:
    HEAP = 0x10000000; HEAPSZ = 0x4000000
    STACK = 0x20000000; STACKSZ = 0x200000
    TLS = 0x30000000; TLSSZ = 0x10000
    EXT = 0x40000000          # адреса внешних символов (не PLT)
    RET = 0x50000000          # адрес возврата из call()
    def __init__(self, verbose=False):
        self.I = E.load(); D = E.D; self.v = verbose
        u = self.u = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        phoff = struct.unpack_from('<Q', D, 0x20)[0]; n = struct.unpack_from('<H', D, 0x38)[0]
        maps = []
        for i in range(n):
            t, fl, off, va, pa, fs, ms, a = struct.unpack_from('<IIQQQQQQ', D, phoff + i * 56)
            if t != 1: continue
            lo, hi = al(va), au(va + ms)
            maps.append((lo, hi, off, va, fs))
        # слить пересечения
        maps.sort(); merged = []
        for lo, hi, off, va, fs in maps:
            if merged and lo < merged[-1][1]: merged[-1][1] = max(merged[-1][1], hi)
            else: merged.append([lo, hi])
        for lo, hi in merged: u.mem_map(lo, hi - lo)
        for lo, hi, off, va, fs in maps: u.mem_write(va, D[off:off + fs])
        for base, sz in ((self.HEAP, self.HEAPSZ), (self.STACK, self.STACKSZ), (self.TLS, self.TLSSZ),
                         (self.EXT, 0x100000), (self.RET, PAGE)):
            u.mem_map(base, sz)
        self.heap = self.HEAP + 0x1000
        u.mem_write(self.TLS + 0x28, struct.pack('<Q', 0x1122334455667788))  # stack canary
        u.reg_write(UC_ARM64_REG_TPIDR_EL0, self.TLS)
        # CPACR: включить FP/SIMD
        u.reg_write(UC_ARM64_REG_CPACR_EL1, 0x300000)
        # релокации
        syms = self.I['dynsym']; self.ext = {}; nxt = [self.EXT]
        def extaddr(name):
            if name not in self.ext: self.ext[name] = nxt[0]; nxt[0] += 16
            return self.ext[name]
        for off, (t, a) in E.rela().items():
            if t == 0x403: val = a
            else:
                nm, add = a
                val = extaddr(nm) + add
            try: u.mem_write(off, struct.pack('<Q', val & 0xffffffffffffffff))
            except UcError: pass
        self.extname = {v: k for k, v in self.ext.items()}
        self.plt = self.I['plt']
        self.emutls = {}
        u.hook_add(UC_HOOK_CODE, self._hook_plt, begin=E.PLT[0], end=E.PLT[1])
        u.hook_add(UC_HOOK_CODE, self._hook_ext, begin=self.EXT, end=self.EXT + 0x100000)
        self.stubs = {
            '__emutls_get_address': self._emutls, '_Znwm': self._new, '_Znam': self._new, 'malloc': self._new,
            '_ZdlPv': self._nop, '_ZdaPv': self._nop, 'free': self._nop, '__cxa_atexit': self._nop,
            '__cxa_thread_atexit': self._nop, '__cxa_thread_atexit_impl': self._nop,
            'memcpy': self._memcpy, 'memmove': self._memcpy, 'memset': self._memset, 'strlen': self._strlen,
            '__cxa_guard_acquire': self._guard_acq, '__cxa_guard_release': self._nop,
            'pthread_mutex_lock': self._zero, 'pthread_mutex_unlock': self._zero,
            '__stack_chk_fail': self._fail, 'abort': self._fail,
            'calloc': self._calloc, 'strcmp': self._strcmp, 'memcmp': self._memcmp,
        }
        self.unknown = []
        self.lazy = []
        def inval(uc, access, addr, size, value, ud):
            if len(self.lazy) > 4000: return False
            pg = al(addr)
            try: uc.mem_map(pg, PAGE); self.lazy.append(pg); return True
            except UcError: return False
        u.hook_add(UC_HOOK_MEM_READ_UNMAPPED | UC_HOOK_MEM_WRITE_UNMAPPED, inval)
    # --- память
    def r(self, a, n): return bytes(self.u.mem_read(a, n))
    def q(self, a): return struct.unpack('<Q', self.r(a, 8))[0]
    def w(self, a, b): self.u.mem_write(a, b)
    def cstr(self, a, mx=4096):
        b = self.r(a, mx); return b.split(b'\0')[0]
    def estr(self, a):
        """eastl::basic_string<char> SSO (24 Б): heap-режим, если старший бит байта +0x17 = 1."""
        raw = self.r(a, 24)
        if raw[23] & 0x80:
            p, n = struct.unpack_from('<QQ', raw); return self.r(p, n)
        n = 23 - raw[23]; return raw[:n]
    def alloc(self, n, init=b''):
        a = self.heap; self.heap = (self.heap + n + 15) & ~15
        if init: self.w(a, init)
        return a
    # --- заглушки
    def _x(self, i): return self.u.reg_read(UC_ARM64_REG_X0 + i)
    def _emutls(self):
        ctl = self._x(0)
        if ctl not in self.emutls:
            size, align, obj, templ = struct.unpack('<QQQQ', self.r(ctl, 32))
            buf = self.alloc(max(size, 8))
            if templ: self.w(buf, self.r(templ, size))
            self.emutls[ctl] = buf
        return self.emutls[ctl]
    def _new(self): return self.alloc(max(self._x(0), 1))
    def _calloc(self): n = self._x(0) * self._x(1); a = self.alloc(n); self.w(a, b'\0' * n); return a
    def _nop(self): return 0
    def _zero(self): return 0
    def _guard_acq(self):
        g = self._x(0); b = self.r(g, 1)[0]
        if b: return 0
        self.w(g, b'\1'); return 1
    def _memcpy(self):
        d, s, n = self._x(0), self._x(1), self._x(2)
        if 0 < n < 0x100000: self.w(d, self.r(s, n))
        return d
    def _memset(self):
        d, c, n = self._x(0), self._x(1), self._x(2)
        if 0 < n < 0x100000: self.w(d, bytes([c & 0xff]) * n)
        return d
    def _strlen(self): return len(self.cstr(self._x(0)))
    def _strcmp(self):
        a, b = self.cstr(self._x(0)), self.cstr(self._x(1)); return (a > b) - (a < b)
    def _memcmp(self):
        a, b = self.r(self._x(0), self._x(2)), self.r(self._x(1), self._x(2)); return (a > b) - (a < b)
    def _fail(self): raise RuntimeError('fail stub at lr=%x' % self.u.reg_read(UC_ARM64_REG_LR))
    def _dispatch(self, name):
        f = self.stubs.get(name)
        if f is None:
            self.unknown.append(name)
            if self.v: print('  [stub?]', name, 'lr=%x' % self.u.reg_read(UC_ARM64_REG_LR))
            ret = 0
        else: ret = f()
        self.u.reg_write(UC_ARM64_REG_X0, ret & 0xffffffffffffffff)
        self.u.reg_write(UC_ARM64_REG_PC, self.u.reg_read(UC_ARM64_REG_LR))
    def _hook_plt(self, uc, addr, size, ud):
        nm = self.plt.get(addr)
        if nm is not None: self._dispatch(nm)
    def _hook_ext(self, uc, addr, size, ud):
        nm = self.extname.get(addr)
        self._dispatch(nm or ('ext_%x' % addr))
    # --- вызов
    def call(self, addr, *args, count=5_000_000, skip=()):
        """skip: адреса функций, вызовы которых подменяются возвратом 0 (или callable(emu)->x0)."""
        u = self.u
        hooks = []
        for s in skip:
            sa, fn = (s if isinstance(s, tuple) else (s, None))
            def h(uc, a, sz, ud, fn=fn):
                ret = fn(self) if fn else 0
                uc.reg_write(UC_ARM64_REG_X0, ret & 0xffffffffffffffff)
                uc.reg_write(UC_ARM64_REG_PC, uc.reg_read(UC_ARM64_REG_LR))
            hooks.append(u.hook_add(UC_HOOK_CODE, h, begin=sa, end=sa))
        for i, a in enumerate(args): u.reg_write(UC_ARM64_REG_X0 + i, a)
        u.reg_write(UC_ARM64_REG_SP, self.STACK + self.STACKSZ - 0x1000)
        u.reg_write(UC_ARM64_REG_LR, self.RET)
        try:
            u.emu_start(addr, self.RET, count=count)
        finally:
            for h in hooks: u.hook_del(h)
        return u.reg_read(UC_ARM64_REG_X0)
