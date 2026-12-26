"""Tests for romiigs.core.patch_engine.

Created in Phase 4.5 of the post-reorg audit after rewriting the
create_patch coalescing loop.  The previous two-nested-while
implementation silently dropped diffs near EOF and desynchronized
`i` on every lookahead hit; we now do a clean two-pointer scan with
an explicit gap threshold.
"""

import pytest

from romiigs.core.patch_engine import PatchEngine


# =============================================================================
# create_patch — correctness of diff detection + coalescing
# =============================================================================

class TestCreatePatch:

    def setup_method(self):
        self.engine = PatchEngine()

    def test_identical_buffers_produce_empty_patch(self):
        orig = bytes(range(256))
        patch = self.engine.create_patch(orig, orig, name="noop")
        assert patch.record_count == 0
        assert patch.total_bytes_changed == 0

    def test_single_byte_diff(self):
        orig = bytearray(32)
        mod = bytearray(32)
        mod[10] = 0xAB
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="one")
        assert patch.record_count == 1
        rec = patch.records[0]
        assert rec.offset == 10
        assert rec.original_data == bytes([0x00])
        assert rec.patched_data == bytes([0xAB])

    def test_adjacent_diffs_coalesce_into_one_record(self):
        orig = bytearray(32)
        mod = bytearray(32)
        mod[5] = 0x11
        mod[6] = 0x22
        mod[7] = 0x33
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="adj")
        assert patch.record_count == 1
        rec = patch.records[0]
        assert rec.offset == 5
        assert rec.original_data == bytes([0, 0, 0])
        assert rec.patched_data == bytes([0x11, 0x22, 0x33])

    def test_close_but_not_adjacent_diffs_coalesce_within_gap(self):
        """Two single-byte diffs separated by 3 equal bytes coalesce
        (GAP_THRESHOLD = 8) into one record covering the entire span."""
        orig = bytearray(32)
        mod = bytearray(32)
        mod[5] = 0xAA
        mod[9] = 0xBB  # 3-byte gap (indices 6,7,8 equal)
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="gap")
        assert patch.record_count == 1
        rec = patch.records[0]
        assert rec.offset == 5
        # Record spans 5..9 inclusive → 5 bytes
        assert len(rec.patched_data) == 5
        assert rec.patched_data == bytes([0xAA, 0, 0, 0, 0xBB])

    def test_far_apart_diffs_become_separate_records(self):
        """Two diffs further apart than GAP_THRESHOLD don't coalesce."""
        orig = bytearray(64)
        mod = bytearray(64)
        mod[5] = 0xAA
        mod[40] = 0xBB  # way beyond 8-byte threshold
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="far")
        assert patch.record_count == 2
        offsets = sorted(r.offset for r in patch.records)
        assert offsets == [5, 40]

    def test_diff_at_eof_is_captured(self):
        """Regression: the pre-fix implementation's `i < min_len - 8`
        guard meant diffs in the final 8 bytes were never coalesced
        and in some edge cases silently dropped."""
        orig = bytearray(32)
        mod = bytearray(32)
        mod[30] = 0xAA
        mod[31] = 0xBB
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="eof")
        assert patch.record_count == 1
        rec = patch.records[0]
        assert rec.offset == 30
        assert rec.patched_data == bytes([0xAA, 0xBB])

    def test_diff_at_very_last_byte(self):
        orig = bytearray(16)
        mod = bytearray(16)
        mod[15] = 0xFF
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="last")
        assert patch.record_count == 1
        assert patch.records[0].offset == 15
        assert patch.records[0].patched_data == bytes([0xFF])

    def test_extension_beyond_original(self):
        orig = bytes(8)
        mod = bytes(16)  # eight extra zero bytes after identical prefix
        patch = self.engine.create_patch(orig, mod, name="grow")
        # No diff in the shared prefix, one tail record for the extension
        assert patch.record_count == 1
        rec = patch.records[0]
        assert rec.offset == 8
        assert rec.original_data == b""
        assert len(rec.patched_data) == 8

    def test_record_count_matches_logical_patches(self):
        """Three well-separated diffs should produce exactly three records."""
        orig = bytearray(128)
        mod = bytearray(128)
        mod[10] = 0x11
        mod[50] = 0x22
        mod[100] = 0x33
        patch = self.engine.create_patch(bytes(orig), bytes(mod), name="three")
        assert patch.record_count == 3
