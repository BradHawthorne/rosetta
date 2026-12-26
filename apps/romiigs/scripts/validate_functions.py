"""Validate function counts in ROM definitions against documentation."""

import json
import re
from pathlib import Path

# Paths (repo-relative)
PROJECT_ROOT = Path(__file__).resolve().parents[2]
definitions_path = PROJECT_ROOT / "romiigs" / "resources" / "rom_definitions"
docs_path = PROJECT_ROOT / "docs" / "api" / "toolbox"
if not docs_path.exists():
    docs_path = PROJECT_ROOT / "docs" / "toolbox"

# Tool name to expected doc filename mapping
TOOL_DOCS = {
    0x01: "TOOL_LOCATOR.md",
    0x02: "MEMORY_MANAGER.md",
    0x03: "MISC_TOOLS.md",
    0x04: "QUICKDRAW.md",
    0x05: "DESK_MANAGER.md",
    0x06: "EVENT_MANAGER.md",
    0x07: "SCHEDULER.md",
    0x08: "SOUND_MANAGER.md",
    0x09: "ADB_MANAGER.md",
    0x0A: "SANE.md",
    0x0B: "INTEGER_MATH.md",
    0x0C: "TEXT_TOOLS.md",
    0x0E: "WINDOW_MANAGER.md",
    0x0F: "MENU_MANAGER.md",
    0x10: "CONTROL_MANAGER.md",
    0x14: "LINEEDIT.md",
    0x15: "DIALOG_MANAGER.md",
    0x16: "SCRAP_MANAGER.md",
    0x19: "NOTE_SYNTHESIZER.md",
    0x1A: "NOTE_SEQUENCER.md",
    0x1B: "FONT_MANAGER.md",
    0x1C: "LIST_MANAGER.md",
}


def count_functions_in_json():
    """Count functions per tool from JSON definitions."""
    tool_functions = {}

    for json_file in definitions_path.glob("rom04_bank_*.json"):
        with open(json_file) as f:
            data = json.load(f)
        for comp in data.get("components", []):
            tool_num_str = comp.get("tool_number")
            if tool_num_str:
                # Convert hex string to integer
                tool_num = int(tool_num_str, 16) if isinstance(tool_num_str, str) else tool_num_str
                functions = comp.get("functions", [])
                if tool_num in tool_functions:
                    tool_functions[tool_num]["count"] += len(functions)
                else:
                    tool_functions[tool_num] = {
                        "name": comp.get("name"),
                        "count": len(functions),
                    }

    return tool_functions


def count_functions_in_doc(doc_path: Path) -> int:
    """Count function entries in a markdown documentation file."""
    if not doc_path.exists():
        return 0

    content = doc_path.read_text(encoding="utf-8")

    # Count function table rows - look for patterns like:
    # | FunctionName | $XXXX | Description |
    # where FunctionName starts with uppercase and $XXXX is a 4-digit hex number
    pattern = r"\| ([A-Z][a-zA-Z0-9]+) \| \$([0-9A-Fa-f]{4}) \|"
    matches = re.findall(pattern, content)

    return len(matches)


def main():
    """Run the validation."""
    tool_functions = count_functions_in_json()


    print("Tool Function Count Validation")
    print("=" * 60)
    print(f"{'Tool':<30} {'JSON':<8} {'Doc':<8} {'Status'}")
    print("-" * 60)

    all_match = True
    for tool_num in sorted(tool_functions.keys()):
        info = tool_functions[tool_num]
        json_count = info["count"]

        # Count functions in documentation
        doc_count = 0
        doc_file = TOOL_DOCS.get(tool_num)
        if doc_file:
            doc_path = docs_path / doc_file
            doc_count = count_functions_in_doc(doc_path)

        # Determine status
        if doc_count == 0:
            status = "(no doc)"
        elif json_count == doc_count:
            status = "OK"
        else:
            status = f"DIFF ({doc_count - json_count:+d})"
            all_match = False

        name = info["name"][:28] if info["name"] else f"Tool ${tool_num:02X}"
        print(f"{name:<30} {json_count:<8} {doc_count:<8} {status}")

    print("-" * 60)
    if all_match:
        print("All function counts match or have no documentation.")
    else:
        print("Some mismatches found - documentation may have more detail.")


if __name__ == "__main__":
    main()
