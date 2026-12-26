#!/usr/bin/env python3
"""Report complete OMF v2 structures for divergence-manifest authoring.

This is a structural report, not a linked-image equivalence verdict. Unknown,
truncated, or ambiguous encodings are errors; a parsed prefix is never a result.
"""
import sys
import struct

class _ParseError(ValueError):
    def __init__(self, offset, message):
        self.offset = offset
        super().__init__(f"{message} at file offset ${offset:X}")


def _walk_body(data, start, end, symbol_tail, library_entry):
    p = start
    logical = 0
    records = []

    def take(n):
        nonlocal p
        if n < 0 or n > end - p:
            raise _ParseError(p, 'truncated OMF record')
        value = data[p:p + n]
        p += n
        return value

    def number(n=4, signed=False):
        return int.from_bytes(take(n), 'little', signed=signed)

    def name():
        return take(number(1)).decode('latin-1')

    def expression():
        begin = p
        while True:
            token = number(1)
            if token == 0:
                return data[begin:p]
            if token == 0x80 or 1 <= token <= 0x12:
                continue
            if token in (0x81, 0x87):
                take(4)
            elif 0x82 <= token <= 0x86:
                name()
            else:
                raise _ParseError(p - 1, f'unsupported OMF expression token ${token:02X}')

    def attributes(size):
        attrs = take(size)
        operation = attrs[0 if size == 5 else 2]
        if not (65 <= operation <= 90 or 97 <= operation <= 122):
            raise _ParseError(p - size, 'invalid OMF symbol operation attribute')
        return attrs, operation

    while p < end:
        offset = p
        op = number(1)
        if op == 0:
            if any(data[p:end]):
                raise _ParseError(p, 'non-padding bytes after END')
            records.append(('END', offset))
            if p < end:
                records.append(('PADDING', p, end - p))
            return records, logical
        if op <= 0xDF:
            take(op)
            records.append(('CONST', offset, op))
            logical += op
        elif op in (0xE0, 0xF1, 0xF2):
            value = number()
            kind = {0xE0: 'ALIGN', 0xF1: 'DS', 0xF2: 'LCONST'}[op]
            records.append((kind, offset, value))
            if op == 0xE0:
                if not value:
                    raise _ParseError(offset, 'zero OMF alignment')
                logical = (logical + value - 1) // value * value
            else:
                if op == 0xF2:
                    take(value)
                logical += value
        elif op in (0xE1, 0xE8):
            # Foreign ORG/MEM position semantics lack an independent oracle in
            # this gate. Refuse them rather than fabricate later GLOBAL values.
            raise _ParseError(offset, f'unsupported OMF record ${op:02X} (ORG/MEM semantics)')
        elif op in (0xE4, 0xE5):
            records.append(('USING' if op == 0xE4 else 'STRONG', offset, name()))
        elif op in (0xE6, 0xEF):
            label = name()
            attrs, operation = attributes(symbol_tail)
            value = logical if symbol_tail == 4 else int.from_bytes(attrs[2:5], 'little')
            records.append(('GLOBAL' if op == 0xE6 else 'LOCAL', offset,
                            label, operation, value, attrs))
        elif op in (0xE7, 0xF0):
            label = name()
            attrs, operation = attributes(4)
            records.append(('GEQU' if op == 0xE7 else 'EQU', offset,
                            label, operation, expression(), attrs))
        elif op == 0xF4:
            if library_entry:
                segnum, value, label = number(2), number(), name()
                records.append(('ENTRY_LIBRARY', offset, label, segnum, value))
            else:
                label = name()
                attrs, operation = attributes(5)
                records.append(('ENTRY_LEGACY', offset, label, operation,
                                int.from_bytes(attrs[2:5], 'little'), attrs))
        elif op in (0xE2, 0xE3, 0xF5, 0xF6):
            size, shift = number(1), number(1, signed=True)
            if not 1 <= size <= 4:
                raise _ParseError(offset, 'invalid OMF relocation width')
            width = 2 if op in (0xF5, 0xF6) else 4
            site = number(width)
            file_num = number(2) if op == 0xE3 else 1
            segnum = number(2 if op == 0xE3 else 1) if op in (0xE3, 0xF6) else None
            value = number(width)
            kind = {0xE2: 'RELOC', 0xE3: 'INTERSEG', 0xF5: 'cRELOC', 0xF6: 'cINTERSEG'}[op]
            records.append((kind, offset, size, shift, site, file_num, segnum, value))
        elif op in (0xEB, 0xEC, 0xED, 0xEE, 0xF3):
            size = number(1)
            origin = number() if op == 0xEE else None
            if not size:
                raise _ParseError(offset, 'zero OMF expression width')
            # NUMBYTES reserves output bytes; the RPN terminator frames the
            # expression itself. It is not the encoded record length.
            expr = expression()
            if expr == b'\0':
                raise _ParseError(offset, 'empty or unsupported legacy OMF expression')
            kind = {0xEB: 'EXPR', 0xEC: 'ZEXPR', 0xED: 'BEXPR', 0xEE: 'RELEXPR', 0xF3: 'LEXPR'}[op]
            records.append((kind, offset, size, expr, logical, origin))
            logical += size
        elif op == 0xF7:
            size = number()
            take(size)
            records.append(('SUPER', offset, size))
        else:
            raise _ParseError(offset, f'unsupported OMF record ${op:02X}')
        if logical > 0xFFFFFFFF:
            raise _ParseError(offset, 'OMF logical offset overflow')
    raise _ParseError(p, 'OMF segment has no END record')


def _complete_body(data, start, end):
    results, errors = [], []
    # A legacy stride is accepted only after a complete, bounded walk. A
    # different second interpretation is ambiguity, not permission to guess.
    for symbol_tail in (4, 5):
        for library_entry in (False, True):
            try:
                result = _walk_body(data, start, end, symbol_tail, library_entry)
                if result not in results:
                    results.append(result)
            except _ParseError as error:
                errors.append(error)
    if not results:
        raise max(errors, key=lambda e: e.offset)
    if len(results) > 1:
        raise _ParseError(start, 'ambiguous OMF symbol/ENTRY encoding')
    if any(record[0] == 'ENTRY_LIBRARY' for record in results[0][0]):
        raise _ParseError(start, 'unsupported foreign library ENTRY (OMF-ENTRY)')
    return results[0]


def parse_omf(path):
    with open(path, 'rb') as f:
        data = f.read()
    if not data:
        raise ValueError(f'{path}: empty OMF input')
    segs, pos = [], 0
    try:
        while pos < len(data):
            if len(data) - pos < 44:
                raise _ParseError(pos, 'truncated OMF segment header')
            byte_count, res_space, length = struct.unpack_from('<III', data, pos)
            if byte_count < 44 or byte_count > len(data) - pos:
                raise _ParseError(pos, 'invalid OMF segment BYTECNT')
            if data[pos + 13:pos + 16] != b'\0\x04\x02' or data[pos + 32] != 0:
                raise _ParseError(pos, 'unsupported OMF header (requires v2, NUMLEN 4, LABLEN 0, little endian)')
            kind = struct.unpack_from('<H', data, pos + 20)[0]
            org = struct.unpack_from('<I', data, pos + 24)[0]
            dispname, dispdata = struct.unpack_from('<HH', data, pos + 40)
            if not (44 <= dispname and dispname + 11 <= dispdata < byte_count):
                raise _ParseError(pos, 'invalid OMF name/body displacement')
            name_end = dispname + 11 + data[pos + dispname + 10]
            if name_end > dispdata:
                raise _ParseError(pos + dispname, 'OMF segment name crosses body')
            loadname = data[pos + dispname:pos + dispname + 10].decode('latin-1').rstrip(' \0')
            seg_name = data[pos + dispname + 11:pos + name_end].decode('latin-1')
            records, logical = _complete_body(data, pos + dispdata, pos + byte_count)
            segs.append({'byte_count': byte_count, 'res_space': res_space, 'length': length,
                         'kind': kind, 'org': org, 'loadname': loadname, 'seg_name': seg_name,
                         'records': records, 'logical_length': logical})
            pos += byte_count
    except _ParseError as error:
        raise ValueError(f'{path}: {error}') from error
    return segs

def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} a.omf b.omf"); return 1
    try:
        a = parse_omf(sys.argv[1])
        b = parse_omf(sys.argv[2])
    except (OSError, ValueError) as error:
        print(f'FAIL: cannot compare complete OMF inputs: {error}', file=sys.stderr)
        return 1
    print(f"== {sys.argv[1]} ({len(a)} segments) vs {sys.argv[2]} ({len(b)} segments) ==\n")
    for i in range(max(len(a), len(b))):
        sa = a[i] if i < len(a) else None
        sb = b[i] if i < len(b) else None
        print(f"-- segment {i} --")
        if sa is None:
            print(f"  A: (missing)")
        else:
            print(f"  A: name={sa['seg_name']!r} loadname={sa['loadname']!r} "
                  f"kind=${sa['kind']:04X} org=${sa['org']:06X} "
                  f"length={sa['length']} byte_count={sa['byte_count']}")
        if sb is None:
            print(f"  B: (missing)")
        else:
            print(f"  B: name={sb['seg_name']!r} loadname={sb['loadname']!r} "
                  f"kind=${sb['kind']:04X} org=${sb['org']:06X} "
                  f"length={sb['length']} byte_count={sb['byte_count']}")
        # Record-by-record
        ra = sa['records'] if sa else []
        rb = sb['records'] if sb else []
        print(f"  records  A={len(ra)}  B={len(rb)}")
        for j in range(max(len(ra), len(rb))):
            xa = ra[j] if j < len(ra) else None
            xb = rb[j] if j < len(rb) else None
            mark = "  " if xa == xb else "* "
            print(f"  {mark}[{j:3d}] A={xa}  B={xb}")
    return 0

if __name__ == '__main__':
    sys.exit(main())
