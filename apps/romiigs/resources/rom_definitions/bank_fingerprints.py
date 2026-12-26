"""Auto-generated bank fingerprint database.

This database maps MD5 checksums (first 16 hex chars) to bank identification info.
Format: checksum -> (rom_versions, bank_id, description)

To contribute new ROM versions, open a GitHub issue with the ROM fingerprint/hash
metadata only (never send copyrighted ROM images):
https://github.com/BradHawthorne/rosetta/issues
"""

# Generated: 2026-01-31

BANK_FINGERPRINTS = {
    # Bank $FC - Toolbox Dispatch (shared across all 256KB ROMs)
    "dbe41a805acef4f4": ("ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04", "$FC", "Bank $FC from ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04"),

    # Bank $FD - Toolbox Code (shared across all 256KB ROMs)
    "528356bdc123a63b": ("ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04", "$FD", "Bank $FD from ROM03/ROM03_CHIP/ROM03_TENSPEED/ROM04"),

    # Bank $FE - Toolbox Entry (5 unique variants)
    "56269dfed01739d4": ("ALPHA", "$FE", "Bank $FE from ALPHA"),
    "43ebac058a1cdb68": ("BT/ROM01", "$FE", "Bank $FE from BT/ROM01"),
    "8df632b31362c926": ("ROM01/PVT92", "$FE", "Bank $FE from ROM01/PVT92 (no reset vector)"),
    "bf5adc093be8562f": ("ROM03/ROM03_CHIP/ROM04", "$FE", "Bank $FE from ROM03/ROM03_CHIP/ROM04"),
    "41dfb3c90aa747e3": ("ROM03_TENSPEED", "$FE", "Bank $FE from ROM03_TENSPEED"),

    # Bank $FF - Firmware (7 unique variants)
    "22af41422ef9165c": ("ALPHA", "$FF", "Bank $FF from ALPHA"),
    "fe428384ffdd3812": ("BT", "$FF", "Bank $FF from BT"),
    "6c475f3b12f95bae": ("ROM01", "$FF", "Bank $FF from ROM01"),
    "d7e1242fc086e6ed": ("ROM01/PVT92", "$FF", "Bank $FF from ROM01/PVT92 (reset $FA62)"),
    "e39b6fb81cc9efab": ("ROM03/ROM03_CHIP", "$FF", "Bank $FF from ROM03/ROM03_CHIP"),
    "0e5f2c076a37b310": ("ROM03_TENSPEED", "$FF", "Bank $FF from ROM03_TENSPEED"),
    "c75b0c6934d78b31": ("ROM04", "$FF", "Bank $FF from ROM04"),

    # Special: Empty/Incomplete banks
    "fcd6bcb56c1689fc": ("INCOMPLETE", "ZEROS", "Bank is all zeros (incomplete dump)"),
    "ecb99e6ffea7be1e": ("INCOMPLETE", "ERASED", "Bank is all 0xFF (erased EPROM)"),
}

# Where to report new ROM versions: a GitHub issue carrying the fingerprint/hash
# metadata only. Never attach or send copyrighted ROM images.
ROM_CONTRIBUTION_ISSUES = "https://github.com/BradHawthorne/rosetta/issues"
