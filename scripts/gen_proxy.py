import os, struct

OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'src')
os.makedirs(OUT_DIR, exist_ok=True)

w = open(r'C:\Windows\System32\winmm.dll', 'rb').read()
pe = struct.unpack_from('<I', w, 0x3c)[0]
_, _, ns, _, _, _, osz, _ = struct.unpack_from('<4sHHIIIHH', w, pe)
secs = [struct.unpack_from('<8sIIIIIIHHI', w, pe + 24 + osz + i * 40) for i in range(ns)]

def r2o(rva):
    for _, vs, va, rs, rp, *_ in secs:
        if va <= rva < va + max(vs, rs):
            return rp + (rva - va)
    raise ValueError(f'Unmapped RVA 0x{rva:x}')

exp_rva, _ = struct.unpack_from('<II', w, pe + 24 + 112)
eo = r2o(exp_rva)
_, _, _, _, ord_base, n_funcs, n_names, addr_f, addr_n, addr_o = struct.unpack_from('<IIIIIIIIII', w, eo)

fn_rvas = struct.unpack_from(f'<{n_funcs}I', w, r2o(addr_f))
name_rvas = struct.unpack_from(f'<{n_names}I', w, r2o(addr_n))
name_ords = struct.unpack_from(f'<{n_names}H', w, r2o(addr_o))

ord_to_name = {}
for nrva, oidx in zip(name_rvas, name_ords):
    no = r2o(nrva)
    end = w.index(b'\x00', no)
    ord_to_name[oidx] = w[no:end].decode('ascii')

exports = []
for i in range(n_funcs):
    if fn_rvas[i] == 0:
        continue
    ordinal = ord_base + i
    name = ord_to_name.get(i, None)
    exports.append((len(exports), ordinal, name))

print(f'Generating proxy files for {len(exports)} winmm.dll exports...')

# 1. winmm_exports.inc (C++ array of export names / ordinals)
inc_lines = [
    '// Auto-generated from System32\\winmm.dll',
    f'static constexpr size_t kWinmmExportCount = {len(exports)};',
    'struct WinmmExportDesc { uint16_t ordinal; const char* name; };',
    'static constexpr WinmmExportDesc kWinmmExports[kWinmmExportCount] = {',
]
for idx, ordinal, name in exports:
    cname = f'"{name}"' if name else 'nullptr'
    inc_lines.append(f'    {{{ordinal}, {cname}}},')
inc_lines.append('};')
open(os.path.join(OUT_DIR, 'winmm_exports.inc'), 'w', encoding='utf-8').write('\n'.join(inc_lines) + '\n')

# 2. winmm.def
def_lines = ['LIBRARY winmm', 'EXPORTS']
for idx, ordinal, name in exports:
    sym = f'proxy_stub_{idx}'
    if name:
        def_lines.append(f'    {name}={sym} @{ordinal}')
    else:
        def_lines.append(f'    {sym} @{ordinal} NONAME')
open(os.path.join(OUT_DIR, 'winmm.def'), 'w', encoding='utf-8').write('\n'.join(def_lines) + '\n')

# 3. winmm_proxy.asm (MASM64 x64 lazy-resolving jmp thunks preserving all argument registers)
asm_lines = [
    '; Auto-generated MASM64 winmm.dll proxy thunks',
    'OPTION CASEMAP:NONE',
    '',
    'EXTERN g_winmm_procs:QWORD',
    'EXTERN EnsureWinmmLoaded:PROC',
    '',
    '.code',
    '',
    '; Slow path: save all volatile arg registers (rcx,rdx,r8,r9,xmm0-xmm3) + r10 (index),',
    '; call EnsureWinmmLoaded(), restore registers, and jump to resolved target.',
    'proxy_lazy_dispatch PROC FRAME',
    '    ; On entry: RSP is 16n+8 (normal call entry), r10 = export index',
    '    sub rsp, 88h',
    '    .allocstack 88h',
    '    .endprolog',
    '    mov [rsp+20h], rcx',
    '    mov [rsp+28h], rdx',
    '    mov [rsp+30h], r8',
    '    mov [rsp+38h], r9',
    '    mov [rsp+40h], r10',
    '    movdqu XMMWORD PTR [rsp+48h], xmm0',
    '    movdqu XMMWORD PTR [rsp+58h], xmm1',
    '    movdqu XMMWORD PTR [rsp+68h], xmm2',
    '    movdqu XMMWORD PTR [rsp+78h], xmm3',
    '    call EnsureWinmmLoaded',
    '    mov rcx, [rsp+20h]',
    '    mov rdx, [rsp+28h]',
    '    mov r8,  [rsp+30h]',
    '    mov r9,  [rsp+38h]',
    '    mov r10, [rsp+40h]',
    '    movdqu xmm0, XMMWORD PTR [rsp+48h]',
    '    movdqu xmm1, XMMWORD PTR [rsp+58h]',
    '    movdqu xmm2, XMMWORD PTR [rsp+68h]',
    '    movdqu xmm3, XMMWORD PTR [rsp+78h]',
    '    add rsp, 88h',
    '    lea rax, g_winmm_procs',
    '    mov rax, QWORD PTR [rax + r10*8]',
    '    test rax, rax',
    '    jz short fail_ret',
    '    jmp rax',
    'fail_ret:',
    '    xor eax, eax',
    '    ret',
    'proxy_lazy_dispatch ENDP',
    '',
]

for idx, ordinal, name in exports:
    sym = f'proxy_stub_{idx}'
    off = idx * 8
    asm_lines.append(f'PUBLIC {sym}')
    asm_lines.append(f'{sym} PROC')
    asm_lines.append(f'    mov rax, QWORD PTR [g_winmm_procs + {off}]')
    asm_lines.append(f'    test rax, rax')
    asm_lines.append(f'    jz short lazy_{idx}')
    asm_lines.append(f'    jmp rax')
    asm_lines.append(f'lazy_{idx}:')
    asm_lines.append(f'    mov r10d, {idx}')
    asm_lines.append(f'    jmp proxy_lazy_dispatch')
    asm_lines.append(f'{sym} ENDP')

asm_lines.append('END')
open(os.path.join(OUT_DIR, 'winmm_proxy.asm'), 'w', encoding='utf-8').write('\n'.join(asm_lines) + '\n')
print('Generated winmm_exports.inc, winmm.def, winmm_proxy.asm successfully.')
