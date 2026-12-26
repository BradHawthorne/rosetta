"""ROM patch export formats — BPS and IPS.

Promoted from the former `plugins/builtin/{bps,ips}_export.py` modules
during Phase 7 of the post-reorg audit.  Those modules had been used
as plain imports by ui/comparison/diff_view.py all along; the rest of
the `plugins/` infrastructure (loader, registry, PluginBase, etc.)
was never wired into the GUI and has been archived.

The classes here deliberately have no PluginBase inheritance — they
are plain utilities.  The methods retained (`create_bps_patch`,
`apply_bps_patch`, `create_ips_patch`, `apply_ips_patch`) match what
the rest of romiigs actually calls.
"""

from __future__ import annotations

import struct
import zlib


# =============================================================================
# BPS (Beat Patch System) — supports >16MB files, CRC32 integrity,
# variable-length offsets.  Format: "BPS1" magic + VLI sizes + VLI
# metadata length + metadata bytes + action stream + source CRC +
# target CRC + patch CRC.
# =============================================================================

class BPSPatch:
    """Create and apply BPS patches."""

    @staticmethod
    def encode_vli(value: int) -> bytes:
        """Encode a value as a variable-length integer (BPS format)."""
        result = bytearray()
        while True:
            x = value & 0x7f
            value >>= 7
            if value == 0:
                result.append(0x80 | x)
                break
            result.append(x)
            value -= 1
        return bytes(result)

    @staticmethod
    def decode_vli(data: bytes, offset: int) -> tuple[int, int]:
        """Decode a variable-length integer; return (value, bytes_consumed)."""
        result = 0
        shift = 1
        pos = offset
        while True:
            byte = data[pos]
            result += (byte & 0x7f) * shift
            pos += 1
            if byte & 0x80:
                break
            shift <<= 7
            result += shift
        return result, pos - offset

    def create_bps_patch(self, source: bytes, target: bytes, metadata: str = "") -> bytes:
        """Create a BPS patch from source to target via linear delta."""
        patch = bytearray()
        patch.extend(b'BPS1')
        patch.extend(self.encode_vli(len(source)))
        patch.extend(self.encode_vli(len(target)))

        metadata_bytes = metadata.encode('utf-8') if metadata else b''
        patch.extend(self.encode_vli(len(metadata_bytes)))
        patch.extend(metadata_bytes)

        patch.extend(self._generate_linear_delta(source, target))

        source_crc = zlib.crc32(source) & 0xffffffff
        target_crc = zlib.crc32(target) & 0xffffffff
        patch.extend(struct.pack('<I', source_crc))
        patch.extend(struct.pack('<I', target_crc))

        patch_crc = zlib.crc32(bytes(patch)) & 0xffffffff
        patch.extend(struct.pack('<I', patch_crc))
        return bytes(patch)

    def _generate_linear_delta(self, source: bytes, target: bytes) -> bytes:
        actions = bytearray()
        output_offset = 0

        while output_offset < len(target):
            if output_offset < len(source) and source[output_offset] == target[output_offset]:
                match_len = 0
                while (output_offset + match_len < len(target) and
                       output_offset + match_len < len(source) and
                       source[output_offset + match_len] == target[output_offset + match_len]):
                    match_len += 1
                action_value = ((match_len - 1) << 2) | 0
                actions.extend(self.encode_vli(action_value))
                output_offset += match_len
            else:
                literal_start = output_offset
                while output_offset < len(target):
                    if (output_offset < len(source) and
                        source[output_offset] == target[output_offset]):
                        match_count = 0
                        check_pos = output_offset
                        while (check_pos < len(target) and
                               check_pos < len(source) and
                               source[check_pos] == target[check_pos]):
                            match_count += 1
                            check_pos += 1
                        if match_count >= 3:
                            break
                    output_offset += 1

                literal_len = output_offset - literal_start
                if literal_len > 0:
                    action_value = ((literal_len - 1) << 2) | 1
                    actions.extend(self.encode_vli(action_value))
                    actions.extend(target[literal_start:output_offset])
        return bytes(actions)

    def apply_bps_patch(self, source: bytes, patch: bytes) -> bytes:
        """Apply a BPS patch to source data.  Raises ValueError on
        malformed input or checksum mismatch."""
        if patch[:4] != b'BPS1':
            raise ValueError("Invalid BPS magic header")

        pos = 4
        source_size, consumed = self.decode_vli(patch, pos); pos += consumed
        target_size, consumed = self.decode_vli(patch, pos); pos += consumed
        metadata_size, consumed = self.decode_vli(patch, pos); pos += consumed
        pos += metadata_size

        if len(source) != source_size:
            raise ValueError(f"Source size mismatch: expected {source_size}, got {len(source)}")

        source_crc = struct.unpack('<I', patch[-12:-8])[0]
        target_crc = struct.unpack('<I', patch[-8:-4])[0]
        patch_crc = struct.unpack('<I', patch[-4:])[0]

        if zlib.crc32(patch[:-4]) & 0xffffffff != patch_crc:
            raise ValueError("Patch CRC mismatch")
        if zlib.crc32(source) & 0xffffffff != source_crc:
            raise ValueError("Source CRC mismatch")

        target = bytearray()
        output_offset = 0
        source_rel_offset = 0
        target_rel_offset = 0
        actions_end = len(patch) - 12

        while pos < actions_end:
            action_value, consumed = self.decode_vli(patch, pos); pos += consumed
            action_type = action_value & 3
            length = (action_value >> 2) + 1

            if action_type == 0:  # SourceRead
                for i in range(length):
                    target.append(source[output_offset + i] if output_offset + i < len(source) else 0)
                output_offset += length
            elif action_type == 1:  # TargetRead
                target.extend(patch[pos:pos + length])
                pos += length
                output_offset += length
            elif action_type == 2:  # SourceCopy
                offset_value, consumed = self.decode_vli(patch, pos); pos += consumed
                offset = offset_value >> 1
                if offset_value & 1:
                    offset = -offset
                source_rel_offset += offset
                for i in range(length):
                    target.append(source[source_rel_offset + i] if source_rel_offset + i < len(source) else 0)
                source_rel_offset += length
                output_offset += length
            elif action_type == 3:  # TargetCopy
                offset_value, consumed = self.decode_vli(patch, pos); pos += consumed
                offset = offset_value >> 1
                if offset_value & 1:
                    offset = -offset
                target_rel_offset += offset
                for i in range(length):
                    target.append(target[target_rel_offset + i] if target_rel_offset + i < len(target) else 0)
                target_rel_offset += length
                output_offset += length

        if len(target) != target_size:
            raise ValueError(f"Target size mismatch: expected {target_size}, got {len(target)}")
        if zlib.crc32(bytes(target)) & 0xffffffff != target_crc:
            raise ValueError("Target CRC mismatch")
        return bytes(target)


# =============================================================================
# IPS (International Patching System) — classic, max 16MB (24-bit offsets),
# no checksums, but universally supported by ROM-hacking tools.
# =============================================================================

class IPSPatch:
    """Create and apply IPS patches."""

    def create_ips_patch(self, original: bytes, modified: bytes) -> bytes:
        """Create an IPS patch from two ROM images."""
        patch = bytearray(b'PATCH')
        i = 0
        max_offset = min(len(original), len(modified))

        while i < max_offset:
            while i < max_offset and original[i] == modified[i]:
                i += 1
            if i >= max_offset:
                break

            start = i
            diff_bytes = bytearray()
            while i < max_offset and original[i] != modified[i]:
                diff_bytes.append(modified[i])
                i += 1
                if len(diff_bytes) >= 0xFFFF:
                    break

            if len(diff_bytes) >= 3 and len(set(diff_bytes)) == 1:
                patch.extend(self._encode_rle_record(start, diff_bytes[0], len(diff_bytes)))
            else:
                patch.extend(self._encode_record(start, diff_bytes))

        if len(modified) > len(original):
            extra_start = len(original)
            extra_data = modified[extra_start:]
            while extra_data:
                chunk = extra_data[:0xFFFF]
                extra_data = extra_data[0xFFFF:]
                patch.extend(self._encode_record(extra_start, chunk))
                extra_start += len(chunk)

        patch.extend(b'EOF')
        return bytes(patch)

    def _encode_record(self, offset: int, data: bytes) -> bytes:
        if offset > 0xFFFFFF:
            raise ValueError(f"Offset {offset:X} exceeds IPS 24-bit limit")
        record = bytearray()
        record.append((offset >> 16) & 0xFF)
        record.append((offset >> 8) & 0xFF)
        record.append(offset & 0xFF)
        size = len(data)
        record.append((size >> 8) & 0xFF)
        record.append(size & 0xFF)
        record.extend(data)
        return bytes(record)

    def _encode_rle_record(self, offset: int, byte: int, count: int) -> bytes:
        if offset > 0xFFFFFF:
            raise ValueError(f"Offset {offset:X} exceeds IPS 24-bit limit")
        record = bytearray()
        record.append((offset >> 16) & 0xFF)
        record.append((offset >> 8) & 0xFF)
        record.append(offset & 0xFF)
        record.append(0)  # size=0 signals RLE
        record.append(0)
        record.append((count >> 8) & 0xFF)
        record.append(count & 0xFF)
        record.append(byte)
        return bytes(record)

    def apply_ips_patch(self, rom_data: bytes, patch_data: bytes) -> bytes:
        """Apply an IPS patch to ROM data."""
        result = bytearray(rom_data)
        if patch_data[:5] != b'PATCH':
            raise ValueError("Invalid IPS header")

        pos = 5
        while pos < len(patch_data) - 3:
            if patch_data[pos:pos+3] == b'EOF':
                break
            offset = (patch_data[pos] << 16) | (patch_data[pos+1] << 8) | patch_data[pos+2]
            pos += 3
            size = (patch_data[pos] << 8) | patch_data[pos+1]
            pos += 2

            if size == 0:  # RLE
                count = (patch_data[pos] << 8) | patch_data[pos+1]
                pos += 2
                byte = patch_data[pos]
                pos += 1
                if offset + count > len(result):
                    result.extend(b'\x00' * (offset + count - len(result)))
                for i in range(count):
                    result[offset + i] = byte
            else:
                data = patch_data[pos:pos+size]
                pos += size
                if offset + size > len(result):
                    result.extend(b'\x00' * (offset + size - len(result)))
                result[offset:offset+size] = data

        return bytes(result)


# Back-compat aliases — the pre-Phase-7 import paths used "Plugin" suffixes.
# diff_view.py's imports point at these; the plugins/ tree is archived.
BPSExportPlugin = BPSPatch
IPSExportPlugin = IPSPatch
