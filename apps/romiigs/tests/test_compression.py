"""Tests for compression utilities."""

import pytest
from romiigs.core.compression import (
    CompressionType,
    CompressionResult,
    CompressionEngine,
    RLECompressor,
    LZ4Compressor,
)


class TestRLECompressor:
    """Tests for RLE compression."""

    def test_compress_empty(self):
        """Empty data returns empty."""
        assert RLECompressor.compress(b'') == b''

    def test_compress_single_byte(self):
        """Single byte is stored as literal."""
        result = RLECompressor.compress(b'\x42')
        # Should be: 0x00 (1 literal), 0x42
        assert result == b'\x00\x42'

    def test_compress_run(self):
        """Repeated bytes compress to run."""
        data = bytes([0x55] * 10)
        result = RLECompressor.compress(data)
        # Should be: 0x80 + (10-3) = 0x87, 0x55
        assert len(result) < len(data)
        assert RLECompressor.decompress(result) == data

    def test_compress_mixed(self):
        """Mixed data compresses correctly."""
        data = b'ABCD' + bytes([0xFF] * 20) + b'XYZ'
        result = RLECompressor.compress(data)
        assert len(result) < len(data)
        assert RLECompressor.decompress(result) == data

    def test_roundtrip_random(self):
        """Random data round-trips correctly."""
        import random
        random.seed(42)
        data = bytes(random.randint(0, 255) for _ in range(256))
        result = RLECompressor.compress(data)
        assert RLECompressor.decompress(result) == data

    def test_decompress_empty(self):
        """Empty compressed data returns empty."""
        assert RLECompressor.decompress(b'') == b''

    def test_max_run_length(self):
        """Maximum run length (130 bytes) handled correctly."""
        data = bytes([0xAA] * 130)
        result = RLECompressor.compress(data)
        assert RLECompressor.decompress(result) == data

    def test_long_run_split(self):
        """Runs longer than 130 are split correctly."""
        data = bytes([0xBB] * 260)
        result = RLECompressor.compress(data)
        assert RLECompressor.decompress(result) == data

    def test_decompress_truncated_repeat_raises(self):
        """A repeat-marker byte with no follow-up byte must raise, not
        silently produce empty output (Phase 4.3 regression)."""
        import pytest
        # 0x82 = repeat marker for run-length 5, but no byte follows
        with pytest.raises(ValueError, match="truncated"):
            RLECompressor.decompress(b'\x82')

    def test_decompress_truncated_literal_raises(self):
        """A literal-run header claiming more bytes than remain must
        raise (Phase 4.3 regression)."""
        import pytest
        # 0x03 = literal run of 4 bytes, only 2 follow
        with pytest.raises(ValueError, match="truncated"):
            RLECompressor.decompress(b'\x03\x01\x02')


class TestLZ4Compressor:
    """Tests for LZ4-style compression."""

    def test_compress_small(self):
        """Small data below MIN_MATCH stored as literals."""
        data = b'ABC'
        result = LZ4Compressor.compress(data)
        assert LZ4Compressor.decompress(result) == data

    def test_compress_repeated(self):
        """Repeated patterns compress well."""
        data = b'ABCDABCDABCDABCD'
        result = LZ4Compressor.compress(data)
        assert len(result) <= len(data)
        assert LZ4Compressor.decompress(result) == data

    def test_compress_incompressible(self):
        """Incompressible data still round-trips."""
        data = bytes(range(256))
        result = LZ4Compressor.compress(data)
        assert LZ4Compressor.decompress(result) == data

    def test_roundtrip_code_like(self):
        """Code-like data (mix of patterns) compresses."""
        # Simulate assembly code patterns
        data = bytes([
            0xC2, 0x30,  # REP #$30
            0xA9, 0x00, 0x00,  # LDA #$0000
            0x8D, 0x00, 0x10,  # STA $1000
            0xA9, 0x00, 0x00,  # LDA #$0000 (repeat)
            0x8D, 0x04, 0x10,  # STA $1004
            0xC2, 0x30,  # REP #$30 (repeat)
            0x60,  # RTS
        ] * 10)
        result = LZ4Compressor.compress(data)
        assert LZ4Compressor.decompress(result) == data

    def test_decompress_bad_match_offset_raises(self):
        """LZ4 match with offset that exceeds already-decompressed
        output must raise, not silently wrap a negative index and
        produce scrambled bytes (Phase 4.3 regression).
        """
        import pytest
        data = (
            bytes([0xF0])                # token: literal_len=15, match_len=0+MIN_MATCH=4
            + bytes([0x00])              # extended literal length: +0 → 15 total
            + bytes(range(15))           # 15 literal bytes
            + bytes([0x00, 0x01])        # match offset = 256 (far beyond 15 written)
        )
        with pytest.raises(ValueError, match="bad match offset"):
            LZ4Compressor.decompress(data)

    def test_decompress_empty(self):
        """Empty data decompresses to empty."""
        assert LZ4Compressor.decompress(b'') == b''


class TestCompressionEngine:
    """Tests for the main compression engine."""

    def test_compress_none(self):
        """No compression returns original data."""
        engine = CompressionEngine()
        data = b'test data'
        result = engine.compress(data, CompressionType.NONE)

        assert result.algorithm == CompressionType.NONE
        assert result.data == data
        assert result.original_size == len(data)
        assert result.compressed_size == len(data)

    def test_compress_rle(self):
        """RLE compression produces smaller output for repetitive data."""
        engine = CompressionEngine()
        data = bytes([0x00] * 100)
        result = engine.compress(data, CompressionType.RLE)

        assert result.compressed_size < result.original_size
        assert result.algorithm == CompressionType.RLE
        assert engine.decompress(result) == data

    def test_compress_lz4(self):
        """LZ4 compression works."""
        engine = CompressionEngine()
        data = b'ABCD' * 50
        result = engine.compress(data, CompressionType.LZ4)

        assert result.compressed_size < result.original_size
        assert result.algorithm == CompressionType.LZ4
        assert engine.decompress(result) == data

    def test_compress_best(self):
        """compress_best selects optimal algorithm."""
        engine = CompressionEngine()

        # Highly repetitive - RLE should win
        data_repetitive = bytes([0xFF] * 1000)
        result = engine.compress_best(data_repetitive)
        assert result.compressed_size < len(data_repetitive)

        # Pattern-based - LZ4 might win
        data_patterns = b'HELLO WORLD. ' * 100
        result = engine.compress_best(data_patterns)
        assert result.compressed_size < len(data_patterns)

    def test_incompressible_returns_none(self):
        """Incompressible data returns NONE algorithm."""
        engine = CompressionEngine()
        # Random-looking data won't compress well
        data = bytes(range(128))
        result = engine.compress(data, CompressionType.RLE)

        # If compressed is >= original, should return NONE
        if result.compressed_size >= result.original_size:
            assert result.algorithm == CompressionType.NONE
            assert result.data == data

    def test_estimate_cycles(self):
        """Cycle estimation returns reasonable values."""
        engine = CompressionEngine()
        data = bytes([0x00] * 100)

        result_none = engine.compress(data, CompressionType.NONE)
        result_rle = engine.compress(data, CompressionType.RLE)
        result_lz4 = engine.compress(data, CompressionType.LZ4)

        # No decompression needed for NONE
        assert engine.estimate_decompression_cycles(result_none) == 0

        # RLE is faster than LZ4
        cycles_rle = engine.estimate_decompression_cycles(result_rle)
        cycles_lz4 = engine.estimate_decompression_cycles(result_lz4)
        assert cycles_rle < cycles_lz4

    def test_compression_result_properties(self):
        """CompressionResult computes properties correctly."""
        result = CompressionResult(
            original_size=100,
            compressed_size=60,
            algorithm=CompressionType.LZ4,
            data=b'x' * 60
        )

        assert result.ratio == 0.6
        assert result.savings == 40
        assert result.savings_percent == 40.0

    def test_compression_result_zero_original(self):
        """CompressionResult handles zero original size."""
        result = CompressionResult(
            original_size=0,
            compressed_size=0,
            algorithm=CompressionType.NONE,
            data=b''
        )

        assert result.ratio == 1.0
        assert result.savings == 0
        assert result.savings_percent == 0.0
