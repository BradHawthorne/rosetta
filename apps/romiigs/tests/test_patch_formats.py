"""Tests for romiigs.core.patch_formats — BPS and IPS patch create/apply.

Created in Phase 7 of the audit after promoting bps_export and
ips_export from the archived `plugins/builtin/` tree.  Confirms the
round-trip contract (apply(create(src, tgt), src) == tgt) that the
diff-view UI relies on, without needing any plugin infrastructure.
"""

import pytest

from romiigs.core.patch_formats import BPSPatch, IPSPatch


def _make(size: int, seed: int = 0) -> bytes:
    data = bytearray(size)
    x = seed
    for i in range(size):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        data[i] = (x >> 16) & 0xFF
    return bytes(data)


class TestBPSRoundTrip:
    def test_create_then_apply_recovers_target(self):
        source = _make(256, seed=1)
        target = bytearray(source)
        target[10] = 0xAA
        target[100] = 0xBB
        target[200] = 0xCC
        target_b = bytes(target)

        bps = BPSPatch()
        patch = bps.create_bps_patch(source, target_b, metadata="unit-test")
        recovered = bps.apply_bps_patch(source, patch)
        assert recovered == target_b

    def test_apply_rejects_wrong_source(self):
        source = _make(256, seed=2)
        target = _make(256, seed=3)
        bps = BPSPatch()
        patch = bps.create_bps_patch(source, target)
        wrong_source = _make(256, seed=999)
        with pytest.raises(ValueError, match="Source CRC mismatch"):
            bps.apply_bps_patch(wrong_source, patch)

    def test_apply_rejects_corrupt_patch(self):
        source = _make(128, seed=4)
        target = _make(128, seed=5)
        bps = BPSPatch()
        patch = bytearray(bps.create_bps_patch(source, target))
        # Flip a byte in the action stream (not in the header)
        patch[20] ^= 0xFF
        with pytest.raises(ValueError, match="Patch CRC mismatch"):
            bps.apply_bps_patch(source, bytes(patch))


class TestIPSRoundTrip:
    def test_create_then_apply_recovers_target(self):
        source = _make(256, seed=10)
        target = bytearray(source)
        target[0] = 0x11
        target[128] = 0x22
        target[255] = 0x33
        target_b = bytes(target)

        ips = IPSPatch()
        patch = ips.create_ips_patch(source, target_b)
        assert patch.startswith(b'PATCH')
        assert patch.endswith(b'EOF')
        recovered = ips.apply_ips_patch(source, patch)
        assert recovered == target_b

    def test_rle_record_for_long_run_of_same_byte(self):
        source = bytes(256)
        target = bytearray(source)
        # A 100-byte run of the same value — should encode via RLE
        for i in range(50, 150):
            target[i] = 0xAB
        ips = IPSPatch()
        patch = ips.create_ips_patch(source, bytes(target))
        recovered = ips.apply_ips_patch(source, patch)
        assert recovered == bytes(target)

    def test_extension_bytes_carried_into_patch(self):
        source = bytes(64)
        target = source + bytes([0xAA] * 32)
        ips = IPSPatch()
        patch = ips.create_ips_patch(source, target)
        recovered = ips.apply_ips_patch(source, patch)
        assert recovered == target
