"""Compression utilities for ROM packing.

Provides multiple compression algorithms optimized for 65816 decompression:
- LZ4: Fast decompression, good ratio
- LZSA2: Better ratio, still fast on 65816
- RLE: Simple, instant decompression for repetitive data
"""

import struct
from dataclasses import dataclass
from enum import Enum
from typing import Optional


class CompressionType(Enum):
    """Available compression algorithms."""
    NONE = "none"
    RLE = "rle"
    LZ4 = "lz4"
    LZSA2 = "lzsa2"


@dataclass
class CompressionResult:
    """Result of compressing a data block."""
    original_size: int
    compressed_size: int
    algorithm: CompressionType
    data: bytes

    @property
    def ratio(self) -> float:
        """Compression ratio (compressed/original)."""
        if self.original_size == 0:
            return 1.0
        return self.compressed_size / self.original_size

    @property
    def savings(self) -> int:
        """Bytes saved by compression."""
        return self.original_size - self.compressed_size

    @property
    def savings_percent(self) -> float:
        """Percentage of bytes saved."""
        if self.original_size == 0:
            return 0.0
        return (1.0 - self.ratio) * 100


class RLECompressor:
    """Simple Run-Length Encoding for repetitive data.

    Format:
    - Literal run: 0x00-0x7F followed by N+1 literal bytes
    - Repeat run: 0x80-0xFF means repeat next byte (N-127) times

    Very fast to decompress on 65816 (~10 cycles per byte).
    """

    @staticmethod
    def compress(data: bytes) -> bytes:
        """Compress data using RLE."""
        if not data:
            return b''

        result = bytearray()
        i = 0

        while i < len(data):
            # Look for a run of identical bytes
            run_byte = data[i]
            run_len = 1
            while i + run_len < len(data) and data[i + run_len] == run_byte and run_len < 130:
                run_len += 1

            if run_len >= 3:
                # Repeat run is worth it
                result.append(0x80 + run_len - 3)  # 0x80 = 3 repeats, 0xFF = 130 repeats
                result.append(run_byte)
                i += run_len
            else:
                # Collect literal bytes
                literals = bytearray()
                while i < len(data) and len(literals) < 128:
                    # Check if a run starts here
                    if i + 2 < len(data) and data[i] == data[i+1] == data[i+2]:
                        break
                    literals.append(data[i])
                    i += 1

                if literals:
                    result.append(len(literals) - 1)  # 0x00 = 1 byte, 0x7F = 128 bytes
                    result.extend(literals)

        return bytes(result)

    @staticmethod
    def decompress(data: bytes) -> bytes:
        """Decompress RLE data.

        Raises ValueError on truncated input rather than silently
        truncating output — a corrupt/clipped RLE stream must not
        masquerade as a shorter valid one, otherwise downstream
        consumers can't distinguish real short data from a mangled
        long blob.
        """
        result = bytearray()
        i = 0
        data_len = len(data)

        while i < data_len:
            control = data[i]
            i += 1

            if control < 0x80:
                # Literal run
                count = control + 1
                if i + count > data_len:
                    raise ValueError(
                        f"RLE truncated: literal run of {count} bytes at offset "
                        f"{i - 1} exceeds remaining data ({data_len - i} bytes)"
                    )
                result.extend(data[i:i + count])
                i += count
            else:
                # Repeat run: need one more byte (the byte to repeat)
                count = control - 0x80 + 3
                if i >= data_len:
                    raise ValueError(
                        f"RLE truncated: repeat marker at offset {i - 1} "
                        f"has no byte to repeat"
                    )
                result.extend([data[i]] * count)
                i += 1

        return bytes(result)


class LZ4Compressor:
    """LZ4-style compression optimized for 65816.

    Simplified LZ4 format for fast 65816 decompression:
    - Token byte: (match_len << 4) | literal_len
    - If literal_len == 15, additional length bytes follow
    - Literal bytes
    - Match offset (16-bit little-endian)
    - If match_len == 15, additional length bytes follow

    Decompresses at ~15-20 cycles per byte on 65816.
    """

    MIN_MATCH = 4
    MAX_OFFSET = 65535

    @classmethod
    def compress(cls, data: bytes) -> bytes:
        """Compress data using LZ4-style algorithm."""
        if len(data) < cls.MIN_MATCH:
            # Too small to compress
            return cls._emit_literals(data)

        result = bytearray()
        pos = 0
        literal_start = 0

        # Simple hash table for finding matches
        hash_table: dict[int, int] = {}

        while pos < len(data) - cls.MIN_MATCH:
            # Hash current position
            h = cls._hash4(data, pos)
            match_pos = hash_table.get(h, -1)
            hash_table[h] = pos

            # Check for match
            if match_pos >= 0 and pos - match_pos <= cls.MAX_OFFSET:
                match_len = cls._match_length(data, match_pos, pos)

                if match_len >= cls.MIN_MATCH:
                    # Emit literals before match
                    literals = data[literal_start:pos]
                    offset = pos - match_pos

                    # Emit token + literals + offset + extended match len
                    result.extend(cls._emit_sequence(literals, match_len, offset))

                    # Advance past match
                    pos += match_len
                    literal_start = pos
                    continue

            pos += 1

        # Emit remaining literals
        if literal_start < len(data):
            result.extend(cls._emit_literals(data[literal_start:]))

        return bytes(result)

    @classmethod
    def decompress(cls, data: bytes) -> bytes:
        """Decompress LZ4-style data."""
        result = bytearray()
        i = 0

        while i < len(data):
            token = data[i]
            i += 1

            # Literal length
            lit_len = token & 0x0F
            if lit_len == 15:
                while i < len(data) and data[i] == 255:
                    lit_len += 255
                    i += 1
                if i < len(data):
                    lit_len += data[i]
                    i += 1

            # Copy literals
            result.extend(data[i:i + lit_len])
            i += lit_len

            # Check for end marker (no offset follows last literals)
            if i >= len(data):
                break

            # Match offset
            if i + 1 >= len(data):
                break
            offset = data[i] | (data[i + 1] << 8)
            i += 2

            # Match length
            match_len = (token >> 4) + cls.MIN_MATCH
            if (token >> 4) == 15:
                while i < len(data) and data[i] == 255:
                    match_len += 255
                    i += 1
                if i < len(data):
                    match_len += data[i]
                    i += 1

            # Copy match (can overlap).  Offset must reference output
            # bytes already written — a malformed stream where offset
            # exceeds len(result), or is zero/negative, would otherwise
            # silently wrap the negative index and produce garbage.
            if offset <= 0 or offset > len(result):
                raise ValueError(
                    f"LZ4 bad match offset {offset} at output size "
                    f"{len(result)}; stream is malformed or truncated"
                )
            match_pos = len(result) - offset
            for _ in range(match_len):
                result.append(result[match_pos])
                match_pos += 1

        return bytes(result)

    @staticmethod
    def _hash4(data: bytes, pos: int) -> int:
        """Hash 4 bytes at position."""
        return ((data[pos] << 24) | (data[pos+1] << 16) |
                (data[pos+2] << 8) | data[pos+3]) % 65521

    @staticmethod
    def _match_length(data: bytes, pos1: int, pos2: int) -> int:
        """Find length of match between two positions."""
        length = 0
        while pos2 + length < len(data) and data[pos1 + length] == data[pos2 + length]:
            length += 1
            if length >= 255 + 15:  # Max reasonable match
                break
        return length

    @classmethod
    def _emit_sequence(cls, literals: bytes, match_len: int, offset: int) -> bytes:
        """Emit a literal+match sequence."""
        result = bytearray()

        lit_len = len(literals)
        match_len_adj = match_len - cls.MIN_MATCH

        # Token
        token_lit = min(lit_len, 15)
        token_match = min(match_len_adj, 15)
        result.append((token_match << 4) | token_lit)

        # Extended literal length
        if lit_len >= 15:
            remaining = lit_len - 15
            while remaining >= 255:
                result.append(255)
                remaining -= 255
            result.append(remaining)

        # Literals
        result.extend(literals)

        # Offset (little-endian)
        result.append(offset & 0xFF)
        result.append((offset >> 8) & 0xFF)

        # Extended match length
        if match_len_adj >= 15:
            remaining = match_len_adj - 15
            while remaining >= 255:
                result.append(255)
                remaining -= 255
            result.append(remaining)

        return bytes(result)

    @classmethod
    def _emit_literals(cls, literals: bytes) -> bytes:
        """Emit literals-only block (end of stream)."""
        if not literals:
            return b''

        result = bytearray()
        lit_len = len(literals)

        # Token (no match, so upper nibble is 0)
        token_lit = min(lit_len, 15)
        result.append(token_lit)

        # Extended literal length
        if lit_len >= 15:
            remaining = lit_len - 15
            while remaining >= 255:
                result.append(255)
                remaining -= 255
            result.append(remaining)

        # Literals
        result.extend(literals)

        return bytes(result)


class CompressionEngine:
    """Main compression engine that selects best algorithm."""

    def __init__(self):
        self._rle = RLECompressor()
        self._lz4 = LZ4Compressor()

    def compress(
        self,
        data: bytes,
        algorithm: CompressionType = CompressionType.LZ4
    ) -> CompressionResult:
        """Compress data with specified algorithm."""
        if algorithm == CompressionType.NONE:
            return CompressionResult(
                original_size=len(data),
                compressed_size=len(data),
                algorithm=CompressionType.NONE,
                data=data
            )
        elif algorithm == CompressionType.RLE:
            compressed = self._rle.compress(data)
        elif algorithm == CompressionType.LZ4:
            compressed = self._lz4.compress(data)
        else:
            # Default to LZ4
            compressed = self._lz4.compress(data)

        # Only use compressed if it's actually smaller
        if len(compressed) >= len(data):
            return CompressionResult(
                original_size=len(data),
                compressed_size=len(data),
                algorithm=CompressionType.NONE,
                data=data
            )

        return CompressionResult(
            original_size=len(data),
            compressed_size=len(compressed),
            algorithm=algorithm,
            data=compressed
        )

    def compress_best(self, data: bytes) -> CompressionResult:
        """Try all algorithms and return best result."""
        results = [
            self.compress(data, CompressionType.RLE),
            self.compress(data, CompressionType.LZ4),
        ]

        # Return smallest
        return min(results, key=lambda r: r.compressed_size)

    def decompress(self, result: CompressionResult) -> bytes:
        """Decompress a compression result."""
        if result.algorithm == CompressionType.NONE:
            return result.data
        elif result.algorithm == CompressionType.RLE:
            return self._rle.decompress(result.data)
        elif result.algorithm == CompressionType.LZ4:
            return self._lz4.decompress(result.data)
        else:
            raise ValueError(f"Unknown algorithm: {result.algorithm}")

    def estimate_decompression_cycles(
        self,
        result: CompressionResult
    ) -> int:
        """Estimate 65816 cycles to decompress."""
        if result.algorithm == CompressionType.NONE:
            return 0
        elif result.algorithm == CompressionType.RLE:
            # ~10 cycles per output byte
            return result.original_size * 10
        elif result.algorithm == CompressionType.LZ4:
            # ~18 cycles per output byte
            return result.original_size * 18
        else:
            return result.original_size * 20
