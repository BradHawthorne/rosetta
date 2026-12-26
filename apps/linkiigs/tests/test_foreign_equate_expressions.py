#!/usr/bin/env python3
"""Foreign equate arithmetic must produce values or explicit refusal, never zero.

The records are authored directly from ORCA-Link pass1.asm Gequ/Equ framing.
No assembler-generated equate is used as the input oracle.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from test_foreign_positional_exports import segment, symbol


def value(n: int, token: int = 0x81) -> bytes:
    return bytes((token,)) + struct.pack('<I', n & 0xFFFFFFFF)


def equate(name: str, expr: bytes, *, opcode=0xE7, attrs=b'\0\0G\0') -> bytes:
    return bytes((opcode, len(name))) + name.encode('ascii') + attrs + expr + b'\0'


def main() -> int:
    ap = argparse.ArgumentParser()
    for tool in ('asmiigs', 'linkiigs', 'sim'):
        ap.add_argument('--' + tool, type=Path, required=True)
    args = ap.parse_args()
    tools = {name: getattr(args, name).resolve() for name in ('asmiigs', 'linkiigs', 'sim')}
    failures: list[str] = []
    count = 0
    with tempfile.TemporaryDirectory(prefix='foreign-equates-') as td:
        work = Path(td)

        def run(tool, *argv, rejected=False, diagnostic='equate'):
            nonlocal count
            p = subprocess.run([str(tools[tool]), *map(str, argv)], cwd=work,
                               capture_output=True, text=True, timeout=60)
            count += 1
            if (p.returncode != 0) != rejected:
                failures.append(f'{tool} {argv}: exit {p.returncode}\n{p.stdout}{p.stderr}')
            if rejected and diagnostic not in (p.stdout + p.stderr).lower():
                failures.append(f'{tool}: refusal must identify {diagnostic}\n{p.stdout}{p.stderr}')
            return p.returncode == 0

        source = ''' MACHINE 65816
 LONGA ON
 LONGI ON
Main PROC
 IMPORT ANSWER,OFFSET,PCOFFSET,START
 LDA #ANSWER
 STA >$004000
 LDA #OFFSET
 SEC
 SBC #START
 STA >$004002
 LDA #PCOFFSET
 SEC
 SBC #START
 STA >$004004
 STP
 ENDP
'''
        (work / 'main.s').write_text(source, encoding='ascii')
        if not run('asmiigs', 'main.s', '-o', 'main.omf'):
            print('\n'.join(failures)); return 1
        body = (symbol('START') + b'\x04\xea\xea\xea\xea'
                + equate('ANSWER', value(0xC000) + value(0x30) + b'\x01')
                + equate('OFFSET', value(0, 0x87) + value(3) + b'\x01')
                + equate('PCOFFSET', b'\x80' + value(1) + b'\x02'))
        foreign = segment('FOREIGN', 2, 4, body)
        (work / 'foreign.omf').write_bytes(foreign)
        (work / 'direct.omf').write_bytes((work / 'main.omf').read_bytes() + foreign)
        for base in ('2000', '8000'):
            run('sim', 'direct.omf', base, '4000:16=C030', '4002:16=0003', '4004:16=0003')
        for mode in ([], ['--load-file']):
            for link_base in ('0x2000', '0x8000'):
                if run('linkiigs', 'main.omf', 'foreign.omf', *mode,
                       '--base', link_base, '-o', 'linked.omf'):
                    for base in ('2000', '8000'):
                        run('sim', 'linked.omf', base, '4000:16=C030', '4002:16=0003', '4004:16=0003')

        # EQU/LOCAL metadata must not become visible to external references.
        # A local definition before a real export used to win the bridge's
        # unfiltered name scan, while linkiigs correctly selected the export.
        import_answer = b'\x01\xa9\xeb\x02\x83\x06ANSWER\0\x05\x8f\x00\x40\x00\xdb'
        for local_record in (equate('ANSWER', value(3), opcode=0xF0),
                             symbol('ANSWER', 0xEF)):
            for same_segment in (False, True):
                scoped = segment('MAIN', 1, 8, import_answer + (local_record if same_segment else b''))
                scoped += segment('LOCAL', 2, 1, b'\x01\xea' + (b'' if same_segment else local_record))
                (work / 'missing_global.omf').write_bytes(scoped)
                run('sim', 'missing_global.omf', '2000', '4000:16=0000',
                    rejected=True, diagnostic='unresolved external')
                scoped += segment('GLOBAL', 3, 1, b'\x01\xea' + equate('ANSWER', value(9)))
                (work / 'local_scope.omf').write_bytes(scoped)
                for base in ('2000', '8000'):
                    run('sim', 'local_scope.omf', base, '4000:16=0009')

        # The direct OMF bridge must apply the same symbol/addend/selector
        # expression as the linker. A leading STP lets assertions inspect the
        # complete four-byte patch, including bits above the CPU's word size.
        bridge_cases = [
            ('positive_addend', b'\x83\x06ANSWER' + value(7) + b'\x01', 0x9234567F),
            ('negative_addend', b'\x83\x06ANSWER' + value(-0x80) + b'\x01', 0x923455F8),
            ('difference_addend', b'\x83\x06ANSWER\x83\x05OTHER\x02' + value(7) + b'\x01', 0x27),
        ]
        for shift in (32, 127, -32, -127, -128):
            bridge_cases.append((f'shift_{shift}', b'\x83\x06ANSWER' + value(shift) + b'\x07', 0))
        for name, expression, expected in bridge_cases:
            records = (b'\x01\xdb\xeb\x04' + expression + b'\0'
                       + equate('ANSWER', value(0x92345678))
                       + equate('OTHER', value(0x92345658)))
            (work / 'bridge.omf').write_bytes(segment('BRIDGE', 1, 5, records))
            for base in (0x2000, 0x8000):
                run('sim', 'bridge.omf', f'{base:X}', f'{base + 1:X}:32={expected:X}')

        missing_second = b'\x01\xdb\xeb\x04\x83\x06ANSWER\x83\x07MISSING\x02\0'
        missing_second += equate('ANSWER', value(9))
        (work / 'missing_second.omf').write_bytes(segment('MISSING', 1, 5, missing_second))
        run('sim', 'missing_second.omf', '2000', '2001:32=00000000',
            rejected=True, diagnostic='unresolved external')

        # Independently authored generic EXPR records exercise the evaluator
        # after link placement, outside the equate-folding path. Apple's
        # Loader Relocation.a adds a load base to the stored value; it cannot
        # retain negative coefficients or shifted-address cancellation.
        segdisp = lambda n: value(n, 0x87)
        shifted = lambda expression: expression + value(-8) + b'\x07'
        generic_values = (
            (value(0x6000) + value(0x1234) + b'\x02', lambda base: 0x4DCC),
            (segdisp(4) + value(0x10) + b'\x01', lambda base: base + 0x14),
            (segdisp(0x123) + segdisp(0x23) + b'\x02', lambda base: 0x100),
        )

        def generic_object(expression):
            records = b'\x01\xdb\xeb\x04' + expression + b'\0' + symbol('TARGET') + b'\x01\xea'
            return segment('GENERIC', 1, 6, records)

        for expression, expected in generic_values:
            (work / 'generic.omf').write_bytes(generic_object(expression))
            for mode in ([], ['--load-file']):
                for link_base in (0x2000, 0x20FF):
                    if run('linkiigs', 'generic.omf', *mode, '--base', hex(link_base), '-o', 'generic-linked.omf'):
                        for load_base in (0x2000, 0x20FF):
                            run('sim', 'generic-linked.omf', f'{load_base:X}',
                                f'{load_base + 1:X}:32={expected(load_base):X}')
        unsupported_generic = {
            'negative_segment': value(0x6000) + segdisp(4) + b'\x02',
            'negative_pc': value(0x6000) + b'\x80\x02',
            'negative_symbol': value(0x6000) + b'\x83\x06TARGET\x02',
            'shifted_negative': shifted(value(0x6000) + segdisp(4) + b'\x02'),
            'hidden_coefficient': shifted(segdisp(0) + value(0) + segdisp(0) + b'\x02\x02'),
            'shift_minus_address': shifted(segdisp(0)) + segdisp(0) + b'\x02',
            'address_minus_shift': segdisp(0) + shifted(segdisp(0)) + b'\x02',
            'shifted_difference_carry': shifted(segdisp(0xFF)) + shifted(segdisp(0)) + b'\x02',
            'identical_shifted_difference': shifted(segdisp(0)) + shifted(segdisp(0)) + b'\x02',
        }
        for name, expression in unsupported_generic.items():
            (work / 'generic.omf').write_bytes(generic_object(expression))
            for mode in ([], ['--load-file']):
                run('linkiigs', 'generic.omf', *mode, '--base', '0x2000', '-o', f'{name}.omf',
                    rejected=True, diagnostic='expression')

        # A relative difference is constant only with a proven common input
        # segment base. PC/SegDisp and current labels remain interchangeable;
        # later output-group packing is not an evaluator identity guarantee.
        start_ref = b'\x83\x05START'
        target_ref = b'\x83\x06TARGET'
        same_base_values = (
            (0xEB, 4, target_ref + start_ref + b'\x02', lambda base: 5),
            (0xEB, 4, target_ref + b'\x80\x02', lambda base: 4),
            (0xEB, 4, b'\x80' + start_ref + b'\x02', lambda base: 1),
            (0xEB, 4, target_ref + segdisp(0) + b'\x02', lambda base: 5),
            (0xEB, 4, segdisp(0) + start_ref + b'\x02', lambda base: 0),
            (0xEB, 4, target_ref + start_ref + b'\x02\x80\x01', lambda base: base + 6),
            (0xEE, 2, target_ref + start_ref + b'\x02\x80\x01', lambda base: 3),
        )
        for opcode, width, expression, expected in same_base_values:
            record = bytes((opcode, width)) + (b'\0' * 4 if opcode == 0xEE else b'')
            body = symbol('START') + b'\x01\xdb' + record + expression + b'\0'
            body += symbol('TARGET') + b'\x01\xea'
            (work / 'same-base.omf').write_bytes(segment('SAMEBASE', 1, width + 2, body))
            for mode in ([], ['--load-file']):
                for link_base in (0x2000, 0x8000):
                    if run('linkiigs', 'same-base.omf', *mode, '--base', hex(link_base), '-o', 'same-base-linked.omf'):
                        for load_base in (0x2000, 0x8000):
                            run('sim', 'same-base-linked.omf', f'{load_base:X}',
                                f'{load_base+1:X}:{width*8}={expected(load_base):X}')
        mixed_base_expressions = (
            target_ref + start_ref + b'\x02',
            target_ref + b'\x80\x02',
            b'\x80' + target_ref + b'\x02',
            target_ref + start_ref + b'\x02\x80\x01',
        )
        foreign_target = bytearray(segment('FOREIGNBASE', 2, 1, symbol('TARGET') + b'\x01\xea'))
        # Ledger LNK-56: an ORG AHEAD of the group's anchor ($2000) is now
        # honoured inside one -lseg (zero-filled), which makes the distance
        # constant.  An ORG BEHIND it cannot be honoured and is packed, so the
        # ORG distance and the output distance differ and stay refused.
        struct.pack_into('<I', foreign_target, 24, 0x1000)
        (work / 'foreign-base.omf').write_bytes(foreign_target)
        for opcode, width in ((0xEB, 4), (0xEE, 2)):
            record = bytes((opcode, width)) + (b'\0' * 4 if opcode == 0xEE else b'')
            for expression in mixed_base_expressions:
                body = symbol('START') + b'\x01\xdb' + record + expression + b'\0'
                mixed = bytearray(segment('MIXEDBASE', 1, width + 1, body))
                struct.pack_into('<I', mixed, 24, 0x2000)
                (work / 'mixed-base.omf').write_bytes(mixed)
                for mode in ([], ['--load-file']):
                    for groups in ([], ['-lseg', 'OTHER']):
                        run('linkiigs', *mode, '-lseg', 'FIRST', 'mixed-base.omf',
                            *groups, 'foreign-base.omf', '--base', '0x2000', '-o', 'mixed-base-linked.omf',
                            rejected=True, diagnostic='expression')

        # ORCA-Link 2.2.0 pass2.asm BExpr (62-124), RelExpr (1350-1418),
        # and ZExpr (1634-1666) define width-sensitive guarded records. Check
        # linked bytes as loaded, including origin and BRL wrap, rather than
        # duplicating the linker's predicates in a unit test.
        guarded_values = [
            ('z_byte', 0xEC, 1, value(0xFF), 0, 0xFF),
            ('z_word', 0xEC, 2, value(0xFFFF), 0, 0xFFFF),
            ('z_long', 0xEC, 3, value(0xFFFFFF), 0, 0xFFFFFF),
            ('z_dword', 0xEC, 4, value(0xFFFFFFFF), 0, 0xFFFFFFFF),
            ('z_named_word', 0xEC, 2, b'\x83\x03EXT', 0, 0x1234),
            ('b_byte', 0xED, 1, value(0x2005), 0, 5),
            ('b_word', 0xED, 2, value(0x2345), 0, 0x2345),
            ('b_long', 0xED, 3, value(0x123456), 0, 0x123456),
            ('b_dword', 0xED, 4, value(0xFFFFFFFF), 0, 0xFFFFFFFF),
            ('rel_origin', 0xEE, 2, segdisp(9), 2, 6),
            ('rel_origin_legacy_signature', 0xEE, 2, segdisp(0x8309), 0x8300, 8),
            ('rel_pc', 0xEE, 2, b'\x80', 2, 0xFFFE),
            ('rel_byte_max', 0xEE, 1, segdisp(128), 0, 0x7F),
            ('rel_byte_min', 0xEE, 1, segdisp(0), 127, 0x80),
            ('rel_word_wrap', 0xEE, 2, segdisp(0x8001), 0, 0x8000),
            ('rel_word_max', 0xEE, 2, segdisp(0x10000), 0, 0xFFFF),
            ('rel_word_min', 0xEE, 2, segdisp(0), 0xFFFF, 0),
            ('rel_long_max', 0xEE, 3, segdisp(0x1000000), 0, 0xFFFFFF),
            ('rel_long_min', 0xEE, 3, segdisp(0), 0xFFFFFF, 0),
            ('rel_dword', 0xEE, 4, segdisp(0x80000001), 0, 0x80000000),
        ]
        guarded_rejections = [
            ('z_byte_overflow', 0xEC, 1, value(0x100), 0),
            ('z_word_overflow', 0xEC, 2, value(0x10000), 0),
            ('z_long_overflow', 0xEC, 3, value(0x1000000), 0),
            ('z_relative', 0xEC, 4, segdisp(0), 0),
            ('z_named_truncation', 0xEC, 1, b'\x83\x03EXT', 0),
            ('b_byte_page', 0xED, 1, value(0x2105), 0),
            ('b_word_bank', 0xED, 2, value(0x12005), 0),
            ('b_long_topbyte', 0xED, 3, value(0x1000000), 0),
            ('b_named_truncation', 0xED, 1, b'\x83\x03EXT', 0),
            ('rel_byte_above', 0xEE, 1, segdisp(129), 0),
            ('rel_byte_below', 0xEE, 1, segdisp(0), 128),
            ('rel_word_above', 0xEE, 2, segdisp(0x10001), 0),
            ('rel_word_below', 0xEE, 2, segdisp(0), 0x10000),
            ('rel_long_above', 0xEE, 3, segdisp(0x1000001), 0),
            ('rel_long_below', 0xEE, 3, segdisp(0), 0x1000000),
            ('rel_shifted', 0xEE, 2, shifted(segdisp(0)), 0),
            ('rel_absolute_load', 0xEE, 2, value(0x2009), 2),
        ]

        def guarded_object(opcode, width, expression, origin=0):
            record = bytes((opcode, width))
            if opcode == 0xEE:
                record += struct.pack('<I', origin)
            records = b'\x01\xdb' + record + expression + b'\0'
            records += equate('EXT', value(0x1234))
            return segment('GUARDED', 1, 1 + width, records)

        def patch_assertions(base, width, expected):
            if width == 3:
                return (f'{base+1:X}:16={expected & 0xFFFF:X}',
                        f'{base+3:X}:8={expected >> 16:X}')
            return (f'{base+1:X}:{width*8}={expected:X}',)

        for name, opcode, width, expression, origin, expected in guarded_values:
            (work / 'guarded.omf').write_bytes(guarded_object(opcode, width, expression, origin))
            for mode in ([], ['--load-file']):
                if run('linkiigs', 'guarded.omf', *mode, '--base', '0x2000', '-o', 'guarded-linked.omf'):
                    # A narrow absolute BEXPR has a page/bank obligation at
                    # its declared placement, not arbitrary future load bases.
                    bases = (0x2000,) if opcode == 0xED and width < 3 else (0x2000, 0x8000)
                    for base in bases:
                        run('sim', 'guarded-linked.omf', f'{base:X}',
                            *patch_assertions(base, width, expected))
        for name, opcode, width, expression, origin in guarded_rejections:
            (work / 'guarded.omf').write_bytes(guarded_object(opcode, width, expression, origin))
            diagnostic = {0xEC: 'zexpr', 0xED: 'bexpr', 0xEE: 'relexpr'}[opcode]
            for mode in ([], ['--load-file']):
                run('linkiigs', 'guarded.omf', *mode, '--base', '0x2000', '-o', name + '.omf',
                    rejected=True, diagnostic=diagnostic)

        # An absolute branch target has a valid displacement in a fixed image,
        # but an ordinary positive-base relocation cannot retain it in an OMF
        # load file. Test the explicitly supported fixed-image control.
        (work / 'guarded.omf').write_bytes(guarded_object(0xEE, 2, value(0x2009), 2))
        if run('linkiigs', 'guarded.omf', '--format', 'binary', '--base', '0x2000', '-o', 'guarded.bin'):
            if (work / 'guarded.bin').read_bytes() != b'\xdb\x06\x00':
                failures.append('fixed-image RELEXPR must store displacement 6')

        # Distinct input segments can share one output load base. Conversely,
        # a reference into a separately loaded group must retain that identity.
        target = bytearray(segment('TARGETSEG', 2, 1, symbol('TARGET') + b'\x01\xea'))
        # Ledger LNK-56: inside one -lseg the group keeps this gap (ORG $9000
        # ahead of the $2000 anchor is zero-filled), so the BRL below reaches
        # TARGET $6FFD bytes on; before, packing removed the gap and it was 0.
        struct.pack_into('<I', target, 24, 0x9000)
        (work / 'guarded-target.omf').write_bytes(target)
        for opcode, width in ((0xEE, 2), (0xED, 2), (0xED, 3)):
            grouped = bytearray(guarded_object(opcode, width, b'\x83\x06TARGET', 2))
            struct.pack_into('<I', grouped, 24, 0x2000)
            (work / 'guarded.omf').write_bytes(grouped)
            if opcode == 0xEE:
                if run('linkiigs', '--load-file', '-lseg', 'PACKED', 'guarded.omf',
                       'guarded-target.omf', '--base', '0x2000', '-o', 'packed.omf'):
                    for base in (0x2000, 0x8000):
                        run('sim', 'packed.omf', f'{base:X}', f'{base+1:X}:16=6FFD')
            run('linkiigs', '--load-file', '-lseg', 'FIRST', 'guarded.omf',
                '-lseg', 'SECOND', 'guarded-target.omf', '--base', '0x2000', '-o', 'groups.omf',
                rejected=(opcode == 0xEE or width < 3),
                diagnostic='relexpr' if opcode == 0xEE else 'bexpr')

        # These forms need deferred symbol/attribute semantics. Until supported,
        # both executable consumers must refuse, including an otherwise-unused
        # equate. A reader's successful prefix is not a valid object.
        unsupported = {
            'named': equate('BAD', b'\x83\x07missing'),
            'length': equate('BAD', b'\x84\x05START'),
            'type': equate('BAD', b'\x85\x05START'),
            'count': equate('BAD', b'\x86\x05START'),
            'relocated_shift': equate('BAD', value(0, 0x87) + value(-8) + b'\x07'),
            'stack_underflow': equate('BAD', b'\x01'),
            'truncated_value': equate('BAD', b'\x81'),
            'zero_divisor': equate('BAD', value(5) + value(0) + b'\x04'),
            'zero_modulus': equate('BAD', value(5) + value(0) + b'\x05'),
            'negative_base': equate('BAD', value(3) + value(0, 0x87) + b'\x02'),
            # rel-rel must not hide a coefficient of two behind a constant
            # result. At bases 0 and 1 this yields zero, but at $2000 it is
            # $40; testing two sample bases cannot prove a fold is valid.
            'hidden_base_coefficient': equate(
                'BAD', value(0, 0x87) + value(0) + value(0, 0x87)
                + b'\x02\x02' + value(-8) + b'\x07'),
            'local_named': equate('BAD', b'\x83\x07missing', opcode=0xF0),
        }
        for name, record in unsupported.items():
            (work / 'bad.omf').write_bytes(segment('BAD', 2, 1, b'\x01\xdb' + record))
            run('linkiigs', 'bad.omf', '-o', f'{name}.omf', rejected=True)
            run('sim', 'bad.omf', '2000', '4000:16=0000', rejected=True)
    if failures:
        print(f'FAIL: {count} subprocess checks; ' + '\n'.join(failures))
        return 1
    print(f'PASS: {count} foreign equate execution/refusal checks')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
