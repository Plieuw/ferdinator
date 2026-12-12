#!/usr/bin/env python3
"""Cortex-M4F cycle estimate from a QEMU trace (-d in_asm,exec,nochain).

Counts every executed translation block between fd_mark_start/stop and
weights its instructions with Cortex-M4 timings (TRM): 1 cycle for ALU and
most FPU ops, 2 for single loads/stores (LDR/VLDR/VSTR), 3 for VFMA/VMLA,
14 for VDIV/VSQRT, 1+N for LDM/STM/VLDM/VPUSH, +2 for a taken branch
(approximated: every TB ends in one). Flash wait states are not modelled
(the code cache hides most of them; FASTRUN code runs from SRAM_L).
usage: cycles.py trace.log samples"""
import re, sys
from collections import Counter

def cost(mn, ops):
    m = mn.split('.')[0].rstrip('s') if not mn.startswith('v') else mn.split('.')[0]
    if mn.startswith(('vdiv', 'vsqrt')): return 14
    if mn.startswith(('vfma', 'vfms', 'vmla', 'vmls', 'vnmla', 'vnmls', 'vfnm')): return 3
    if mn.startswith(('vldm', 'vstm', 'vpush', 'vpop', 'ldm', 'stm', 'push', 'pop')):
        n = ops.count(',') + 1
        if '-' in ops:  # register range
            r = re.findall(r'[sdr](\d+)\s*-\s*[sdr](\d+)', ops)
            if r: n = int(r[0][1]) - int(r[0][0]) + 1 + ops.count(',')
        return 1 + n
    if mn.startswith(('vldr', 'vstr', 'ldr', 'str')): return 2
    if mn.startswith(('sdiv', 'udiv')): return 6
    if mn.startswith('vmov') and 'r' in ops.split(',')[0] + ops.split(',')[-1] and 's' in ops: return 1
    return 1

import subprocess, os
ARM = os.environ.get('ARM', 'arm-none-eabi-')
trace, elf, samples = sys.argv[1], sys.argv[2], int(sys.argv[3])
label = sys.argv[4] if len(sys.argv) > 4 else ''
# instruction timings from the ELF disassembly
ins = {}
dis = subprocess.run([ARM + 'objdump', '-d', '--no-show-raw-insn', elf],
                     capture_output=True, text=True).stdout
for ln in dis.splitlines():
    m = re.match(r'\s*([0-9a-f]+):\s+(\S+)\s*(.*)', ln)
    if m and not m.group(2).startswith('.'):
        ins[int(m.group(1), 16)] = (m.group(2), m.group(3).split(';')[0])
syms = subprocess.run([ARM + 'nm', elf], capture_output=True, text=True).stdout
addr = {l.split()[2]: int(l.split()[0], 16) & ~1 for l in syms.splitlines() if len(l.split()) == 3}
mstart, mstop = addr['fd_mark_start'], addr['fd_mark_stop']

size = {}      # TB start -> bytes (QEMU without a disassembler: OBJD-T hex)
tbaddrs = {}   # TB start -> instruction addresses (QEMU with a disassembler)
pending = None
counts = Counter()
on = False
with open(trace, errors='replace') as f:
    for ln in f:
        if ln.startswith('IN:'):
            pending = 'pc'
            continue
        if pending in ('pc', 'body'):
            m = re.match(r'0x([0-9a-f]+):', ln)
            if m:
                a = int(m.group(1), 16)
                if pending == 'pc':
                    tbpc = a
                    size[tbpc] = 0
                    tbaddrs[tbpc] = []
                    pending = 'body'
                tbaddrs[tbpc].append(a)
                continue
            if pending == 'body' and ln.startswith('OBJD-T:'):
                size[tbpc] += len(ln.split(':', 1)[1].strip()) // 2
                continue
            if pending == 'body' and ln.strip() == '':
                pending = None
            if pending == 'body' and not ln.startswith('Trace'):
                continue
            pending = None
        if ln.startswith('Trace'):
            pc = int(ln.split('[')[1].split('/')[1], 16)
            if pc == mstart:
                on = True
            elif pc == mstop:
                on = False
            elif on:
                counts[pc] += 1

def tbcost(pc):
    c, n = 2, 0
    if size.get(pc, 0) > 0:
        end, p = pc + size[pc], pc
        while p < end:
            if p in ins:
                c += cost(*ins[p]); n += 1
            p += 2
    else:
        for p in tbaddrs.get(pc, [pc]):
            if p in ins:
                c += cost(*ins[p]); n += 1
    return c, n

cyc = ins_n = 0
by_fn = Counter()
fnstart = sorted((a, n) for n, a in addr.items())
import bisect
keys = [a for a, _ in fnstart]
for pc, k in counts.items():
    c, n = tbcost(pc)
    cyc += c * k; ins_n += n * k
    j = bisect.bisect_right(keys, pc) - 1
    by_fn[fnstart[j][1] if j >= 0 else '?'] += c * k
print(f"{label}: {cyc / samples:7.0f} cycles/sample ({ins_n / samples:5.0f} instr), "
      f"{100 * cyc / samples * 44117.647 / 180e6:5.1f}% of 180 MHz")
for fn, c in by_fn.most_common(8):
    print(f"      {c / samples:7.0f}  {fn}")

import os
if os.environ.get('LINES_FOR'):
    want = os.environ['LINES_FOR']
    pcs = [pc for pc in counts if (lambda j: j >= 0 and want in fnstart[j][1])(bisect.bisect_right(keys, pc) - 1)]
    if pcs:
        out = subprocess.run([ARM + 'addr2line', '-e', elf] + [hex(p) for p in pcs],
                             capture_output=True, text=True).stdout.split('\n')
        by_line = Counter()
        for pc, ln in zip(pcs, out):
            by_line[ln.split('/')[-1]] += tbcost(pc)[0] * counts[pc]
        for ln, c in by_line.most_common(14):
            print(f"         {c / samples:6.0f}  {ln}")
