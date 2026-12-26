# AI Annotation Setup Guide

This guide explains how to configure romiigs's AI-assisted annotation feature, which uses Ollama (cloud or local) to drive a large-context LLM — by default `gemini-3-flash-preview:cloud` — that generates human-readable comments for 65816 ROM disassembly. The model tag is fully configurable; any Ollama-served model may be substituted.

AI annotation is **opt-in and optional**: the `ollama` client ships behind the `[ai]` extra, and every other romiigs feature works without it.

## Overview

romiigs's AI annotation system:
- Generates contextual comments explaining *why* code exists, not just *what* it does
- Drives a large-context LLM (default `gemini-3-flash-preview:cloud`) for code analysis
- Preserves function boundaries for intelligent chunking
- Stores annotations per-ROM (keyed by MD5 checksum) for persistence
- Supports review workflow: accept, edit, or reject each annotation

## Architecture

### AI Annotation Pipeline

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                         romiigs UI Layer                                │
│  ┌──────────────┐  ┌─────────────────┐  ┌────────────────────────────────┐  │
│  │ Disasm View  │  │ Annotation      │  │ Review Dialog                  │  │
│  │ (triggers    │  │ Panel           │  │ (accept/edit/reject per-line)  │  │
│  │  annotation) │  │ (progress/      │  │                                │  │
│  │              │  │  status)        │  │  ┌──────┬───────┬──────────┐   │  │
│  │ [Select]─────┼──┤                 │  │  │ Addr │ Instr │ Comment  │   │  │
│  │  Range       │  │  ┌──────────┐   │  │  ├──────┼───────┼──────────┤   │  │
│  └──────────────┘  │  │ Progress │   │  │  │$FC00 │LDA #$0│Load flag │   │  │
│                    │  │ ████░░░░ │   │  │  │$FC02 │STA $20│Store to.│   │  │
│                    │  │ 45%      │   │  │  └──────┴───────┴──────────┘   │  │
│                    │  └──────────┘   │  │  [Accept All] [Reject All]    │  │
│                    └────────┬────────┘  └───────────────┬────────────────┘  │
└─────────────────────────────┼───────────────────────────┼───────────────────┘
                              │                           │
                              ▼                           ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                        Annotation Engine                                     │
│  ┌────────────────────────────────────────────────────────────────────────┐ │
│  │                    Request Processing Pipeline                          │ │
│  │                                                                         │ │
│  │  ┌─────────┐    ┌─────────┐    ┌─────────┐    ┌─────────┐             │ │
│  │  │ 1.Chunk │    │ 2.Build │    │ 3.Call  │    │ 4.Parse │             │ │
│  │  │  Code   │───▶│  Prompt │───▶│  LLM    │───▶│Response │             │ │
│  │  │         │    │         │    │         │    │         │             │ │
│  │  └────┬────┘    └────┬────┘    └────┬────┘    └────┬────┘             │ │
│  │       │              │              │              │                   │ │
│  │       ▼              ▼              ▼              ▼                   │ │
│  │  Split at RTS/   Build system   Async call    Parse JSON/            │ │
│  │  RTL/RTI or      + user prompt  to Ollama     markdown               │ │
│  │  max 64 instr    with context   API           response               │ │
│  │                                                                        │ │
│  └────────────────────────────────────────────────────────────────────────┘ │
│                                                                              │
│  ┌─────────────────────────────────────────────────────────────────────────┐│
│  │                      Supporting Modules                                  ││
│  │                                                                          ││
│  │  ┌───────────────┐  ┌───────────────┐  ┌───────────────┐               ││
│  │  │ PromptBuilder │  │ ResponseParser│  │ AnnotationStore│              ││
│  │  │               │  │               │  │                │              ││
│  │  │ • System      │  │ • JSON parse  │  │ • Save to      │              ││
│  │  │   prompt      │  │ • Markdown    │  │   ~/.romiigs/  │              ││
│  │  │ • Few-shot    │  │   fallback    │  │   ai_annots/   │              ││
│  │  │   examples    │  │ • Address     │  │ • Load by ROM  │              ││
│  │  │ • Context     │  │   validation  │  │   checksum     │              ││
│  │  │   assembly    │  │ • Confidence  │  │ • User feedback│              ││
│  │  └───────────────┘  └───────────────┘  └───────────────┘               ││
│  └─────────────────────────────────────────────────────────────────────────┘│
└───────────────────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                         Ollama Backend                                       │
│                                                                              │
│   ┌─────────────────────────────────────────────────────────────────────┐   │
│   │                    Local Server (localhost:11434)                    │   │
│   │                              OR                                      │   │
│   │                    Cloud API (ollama.com + API key)                  │   │
│   └─────────────────────────────────────────────────────────────────────┘   │
│                                                                              │
│   ┌─────────────────────────────────────────────────────────────────────┐   │
│   │                    gemini-3-flash-preview:cloud                      │   │
│   │                                                                      │   │
│   │  Input:                         Output:                              │   │
│   │  ┌─────────────────────┐       ┌─────────────────────────────────┐  │   │
│   │  │ System Prompt       │       │ {                               │  │   │
│   │  │ • 65816 reference   │       │   "annotations": {              │  │   │
│   │  │ • IIGS I/O map      │──────▶│     "FC0000": "Switch to 16-bit│  │   │
│   │  │ • Quality rules     │       │     "FC0002": "Save A for..."   │  │   │
│   │  │ • Few-shot examples │       │   },                            │  │   │
│   │  ├─────────────────────┤       │   "block_summary": "Prologue",  │  │   │
│   │  │ User Prompt         │       │   "confidence": 0.85            │  │   │
│   │  │ • Disassembly       │       │ }                               │  │   │
│   │  │ • 8 before/4 after  │       └─────────────────────────────────┘  │   │
│   │  │ • Known symbols     │                                            │   │
│   │  │ • Component info    │                                            │   │
│   │  └─────────────────────┘                                            │   │
│   └─────────────────────────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Data Flow

```
User Action                    System Response
───────────                    ───────────────
Select range in disasm view
        │
        ▼
Click "Annotate Selection"
        │
        ├───────────────────▶ Chunk code at function boundaries
        │                            │
        │                            ▼
        │                     For each chunk:
        │                     ┌──────────────────────────────────┐
        │                     │ 1. Get disasm lines              │
        │                     │ 2. Get context: 8 before/4 after │
        │                     │ 3. Lookup known symbols nearby   │
        │                     │ 4. Build prompt with context     │
        │                     │ 5. Call Ollama async             │
        │                     │ 6. Parse JSON response           │
        │                     │ 7. Validate addresses exist      │
        │                     └──────────────────────────────────┘
        │                            │
        │                            ▼
        │                     Collect all results
        │                            │
        ◀────────────────────────────┘
        │
        ▼
Review Dialog opens
        │
        ├───▶ [Accept] ───▶ Apply comment to disasm + mark source="ai"
        │
        ├───▶ [Edit]   ───▶ Open editor, then apply edited comment
        │
        └───▶ [Reject] ───▶ Discard, record as rejected

        │
        ▼
Save annotations
        │
        └───▶ Store in ~/.romiigs/ai_annotations/{checksum}.json
```

### Chunking Strategy

```
Code Input (raw):                  Chunks (function-aware):
─────────────────                  ────────────────────────

$FC0000  LDA #$00     ┐            ┌─────────────────────┐
$FC0002  STA $20      │            │ Chunk 1: $FC0000-07 │
$FC0004  JSR $FC0100  │ ──────────▶│ (Function A)        │
$FC0007  RTS          ┘            │ Ends at RTS         │
                                   └─────────────────────┘
$FC0008  PHP          ┐            ┌─────────────────────┐
$FC0009  REP #$30     │            │ Chunk 2: $FC0008-4F │
...64+ instructions...│ ──────────▶│ (Function B, large) │
$FC004F  PLP          │            │ Max 64 instructions │
$FC0050  RTL          ┘            └─────────────────────┘
                                   ┌─────────────────────┐
$FC0051  ...          │ ──────────▶│ Chunk 3: $FC0050-xx │
                                   │ (Function B cont'd) │
                                   └─────────────────────┘

Chunking Rules:
1. Split at RTS ($60) / RTL ($6B) / RTI ($40)
2. Cap at 64 instructions per chunk
3. Skip DATA regions (use RegionMap)
4. Preserve entry point context
```

## Prerequisites

### Inference Backends

romiigs reaches a model through **Ollama**, which can talk to either Ollama's
hosted cloud or a local server. The shipped default model tag
(`gemini-3-flash-preview:cloud`) targets the cloud endpoint, so no local GPU is
required out of the box.

**Cloud inference (default — zero local GPU):**
- Internet connection to Ollama's cloud
- An Ollama API key (from https://ollama.com)
- No large local download and no discrete GPU

**Local inference (optional — offline / privacy):**
- A local `ollama serve` instance (default `http://localhost:11434`)
- A local model pulled via `ollama pull <model>`; VRAM and disk footprint depend
  entirely on the model chosen (a quantized 7–8B model fits comfortably in
  8–12 GB VRAM; larger models need more)
- Set the **Model** field to your local model tag

### Software Requirements

1. **Python ≥ 3.10** with romiigs installed
2. The optional **`ollama`** Python client (installed via the `[ai]` extra)
3. **Ollama** itself — a local install for local inference, or an Ollama cloud
   account plus API key for the default cloud model

## Installation

### Step 1: Install the Ollama Python Package

The `ollama` client is an optional dependency exposed through the `[ai]` extra
(`ollama>=0.4.0`):

```bash
pip install romiigs[ai]
```

From a source checkout, use the editable form:

```bash
pip install -e apps/romiigs[ai]
```

Or install the client on its own:

```bash
pip install "ollama>=0.4.0"
```

### Step 2: Install Ollama (Local Inference)

**Windows:**
Download and run the installer from https://ollama.com/download

**macOS:**
```bash
brew install ollama
```

**Linux:**
```bash
curl -fsSL https://ollama.com/install.sh | sh
```

### Step 3: Choose a Model

**Cloud (default):** the default tag `gemini-3-flash-preview:cloud` runs on
Ollama's cloud, so there is nothing to download locally — you only need an API
key (see Configuration). To use a different cloud model, set the **Model** field
to its cloud tag.

**Local (optional):** pull any capable local model and set the **Model** field
to its tag, e.g.:

```bash
ollama pull qwen2.5-coder:7b   # example local coding model
```

Smaller / quantized tags (e.g. a `q4_k_m` variant) trade some quality for a
smaller VRAM and disk footprint.

### Step 4: Start the Ollama Server (local inference only)

```bash
ollama serve
```

The server listens at `http://localhost:11434` by default. This step is not
needed when using the default cloud model.

## Configuration in romiigs

### Using the Configuration Dialog

1. Open romiigs
2. Go to **Tools > AI Annotation > Configure Ollama...**
3. Set the following:

| Field | Value |
|-------|-------|
| Ollama Host | `http://localhost:11434` (local) or `https://ollama.com` (cloud) |
| Model | `gemini-3-flash-preview:cloud` (default) or any Ollama model tag |
| API Key | Leave empty for local; enter your Ollama cloud key for cloud inference |

The dialog also exposes **Min confidence** and **Low-confidence** sliders
(defaults `0.50` / `0.70`) that gate which annotations are auto-applied versus
flagged for review.

4. Click **Test Connection** to verify
5. Click **OK** to save

The menu path is **Tools > AI Annotation > Configure Ollama…**.

### Configuration File

The Configure Ollama dialog persists its settings to `~/.romiigs/ai_config.json`
as a **flat** JSON object. The API key is deliberately **not** written to disk
for security — re-enter it each session (or supply it through the dialog).

```json
{
  "host": "http://localhost:11434",
  "model": "gemini-3-flash-preview:cloud",
  "min_confidence": 0.5,
  "low_confidence_threshold": 0.7
}
```

| Key | Meaning | Default |
|-----|---------|---------|
| `host` | Ollama endpoint (local server or cloud) | `http://localhost:11434` |
| `model` | Ollama model tag | `gemini-3-flash-preview:cloud` |
| `api_key` | Cloud bearer token (session-only, never persisted) | `null` |
| `min_confidence` | Minimum model confidence required to apply an annotation | `0.5` |
| `low_confidence_threshold` | Below this, annotations are flagged for review | `0.7` |

## Using AI Annotation

### Annotating a Selection

1. In the disassembly view, select a range of code (click and drag, or Shift+click)
2. Go to **Tools > AI Annotation > Annotate Selection** (or press `Ctrl+Shift+A`)
3. Watch progress in the Annotation Panel (bottom tab)
4. Review generated annotations in the dialog

### Annotating a Component

1. Navigate to a known component (e.g., Memory Manager)
2. Go to **Tools > AI Annotation > Annotate Component...**
3. Select the component from the dropdown
4. The entire component range is annotated

### Annotating Full ROM

1. Go to **Tools > AI Annotation > Annotate Full ROM...**
2. Confirm the operation (this can be time-consuming)
3. Annotations are generated for all CODE regions

### Reviewing Annotations

The Review Dialog displays:

| Column | Description |
|--------|-------------|
| Address | ROM address ($XXXXXX) |
| Instruction | Mnemonic and operand (e.g., `LDA #$00`) |
| AI Comment | Generated annotation |
| Action | Accept / Reject buttons |

- **Accept**: Apply the comment to the disassembly
- **Reject**: Discard the comment
- **Accept All**: Apply all annotations at once
- **Reject All**: Discard all annotations

Accepted annotations are recorded with `source="ai"` and rendered in the
disassembly view's dedicated AI-annotation style, distinguishing them from
user-authored and auto-generated comments.

### Loading Saved Annotations

Previously generated annotations are saved per-ROM:

1. Load the same ROM file
2. Go to **Tools > AI Annotation > Load Saved AI Annotations**
3. All previously accepted annotations are restored

Storage location: `~/.romiigs/ai_annotations/{md5_checksum}.json`
(session checkpoints live under `~/.romiigs/ai_annotations/checkpoints/`).

### Bank-Level Cache Reuse

Annotations are additionally cached per **64 KB bank checksum**, so an
already-annotated bank that recurs in another ROM image is reused automatically
rather than re-annotated. When you re-annotate a bank that already has cached
results, romiigs prompts to **Overwrite** (re-run with the current model),
**Update** (annotate only still-blank addresses), or **Cancel** — defaulting to
Overwrite when the configured model differs from the one that produced the cache.
Inspect the cache via **Tools > AI Annotation > View Bank Cache Info…**.

## Annotation Quality

### How the Model Generates Comments

The system prompt instructs the model to write academically detailed, educational comments, directing it to:

1. **Explain intent, not syntax** - "Save tool number for dispatch" not "Push A"
2. **Name hardware registers** - "$C000" becomes "KBD - Keyboard data"
3. **Reference toolbox functions** - Identify Tool Locator, Memory Manager calls
4. **Note processor mode** - Flag REP/SEP changes affecting accumulator width
5. **Be thorough and educational** — annotations are academically detailed (why over what), roughly 15-300 characters, not terse one-liners

### Context Provided to the Model

Each annotation request includes:

- **System prompt**: 65816 architecture reference, Apple IIGS I/O map, quality rules
- **Component info**: Name, description, entry points
- **Context before/after**: 8 preceding and 4 following instructions
- **Known symbols**: Labels within ±256 bytes of the target
- **Region types**: Whether surrounding areas are CODE, DATA, etc.
- **Toolbox reference corpus**: Function docs drawn from the repo-root
  `docs/api/toolbox` Markdown set

> **Reference loading is CWD-independent.** The toolbox reference corpus is
> located through the marker-based repo-root resolver in `core/paths.py`
> (`find_repo_root` / `find_docs_base` / `find_toolbox_docs`), which walks up
> to the `docs/api/toolbox` marker. This replaced the earlier fixed
> parent-count logic, whose off-by-one miscount could load the corpus empty
> depending on launch directory. romiigs consumes only `*.md` files from that
> corpus at runtime.

### Improving Annotation Quality

1. **Load ROM definitions first** - Provides component boundaries and symbols
2. **Use listing files** - Imports existing symbols and comments
3. **Annotate functions, not random ranges** - Function boundaries help context
4. **Review and edit** - Human review improves training data quality
5. **Leverage auto-comments** - The disassembler provides authoritative context:
   - I/O register names (prevents AI from confusing $C036 with speaker)
   - Toolbox call decoding (tells AI exactly which tool function is called)
   - Processor mode tracking (AI sees current M/X flag state)
   - These auto-comments are marked as `[KNOWN: ...]` facts in the AI prompt

### Auto-Comment Integration with AI

The disassembler's auto-comments provide ground truth that improves AI annotation accuracy:

| Auto-Comment Type | How It Helps AI |
|-------------------|-----------------|
| I/O registers | Prevents soft switch name confusion (common LLM error) |
| Toolbox calls | Provides exact tool/function names for context |
| Mode changes | Tells AI current register width for operand analysis |
| Idioms | Explains standard 65816 patterns the AI might not recognize |
| Patterns | Flags recognized sequences (loops, toolbox error-handling branches, common stores) |

Auto-comments marked with authoritative sources (`auto_io`, `auto_toolbox`, `auto_mode`, `auto_idiom`, `auto_pattern`) are passed to the AI as facts it must not contradict. (`auto_os` GS/OS-call comments are generated but are not in this authoritative set, so they are not surfaced as `[KNOWN: …]` facts.)

## Troubleshooting

### "Connection refused" Error

**Cause**: Ollama server not running

**Fix**:
```bash
ollama serve
```

### "Model not found" Error

**Cause**: The configured model tag is not available on the endpoint

**Fix**: For a local model, pull it first (`ollama pull <model>`); for the
default cloud model, confirm the tag and that a valid API key is set:
```bash
ollama pull qwen2.5-coder:7b   # local example
```

### Out of Memory (OOM) During Inference

**Cause**: Insufficient VRAM for the local model

**Fix**: Switch to a smaller or quantized local model (e.g. a `q4_k_m` tag),
then update the model name in romiigs's configuration — or use the default
cloud model, which needs no local VRAM.

### Slow Annotation Speed

**Local inference**: Speed depends on GPU. RTX 4090 processes ~2-5 instructions/second.

**Solutions**:
- Use cloud inference for faster throughput
- Reduce chunk size by annotating smaller selections
- Use quantized models (slightly faster inference)

### API Key Invalid (Cloud)

**Cause**: Incorrect or expired API key

**Fix**:
1. Log in to https://ollama.com
2. Generate a new API key
3. Enter it in the Configuration dialog

### Annotations Seem Incorrect

**Causes**:
- Model hallucination (mitigated by the confidence thresholds and by the
  authoritative `[KNOWN: …]` auto-comment facts, but never fully eliminated)
- Insufficient context
- Data regions misidentified as code

**Fixes**:
1. Use the Review dialog to reject bad annotations
2. Ensure RegionMap correctly identifies CODE vs DATA
3. Provide more context by annotating larger ranges

## Performance Estimates

| Scope | Instructions | Local Time | Cloud Time |
|-------|-------------|------------|------------|
| Selection (64 inst) | 64 | ~30s | ~5s |
| Function | 100-500 | 1-5 min | 15-60s |
| Component | 1K-10K | 15-60 min | 3-10 min |
| Full ROM (256KB) | ~50K CODE | 4-8 hours | 30-60 min |

*Times are approximate and depend on hardware/network conditions.*

## Advanced Configuration

### Where Settings Live

AI settings are read from `~/.romiigs/ai_config.json` (written by the Configure
Ollama dialog); the engine also accepts them directly through its constructor.
romiigs passes the host to the Ollama client **explicitly**, so it does not
consult the `ollama` client's own environment variables (e.g. `OLLAMA_HOST`) for
its configuration — there are no romiigs-specific AI environment variables.

### Programmatic Usage

`AnnotationEngine.apply_results` returns a `(applied, skipped)` tuple, and
`annotate_range` is a coroutine, so drive it from an async context:

```python
from romiigs.core.ai_annotation import AnnotationEngine

engine = AnnotationEngine(
    ollama_host="http://localhost:11434",
    rom_data=rom_bytes,
    base_address=0xFC0000,
    disassembler=disasm,
    model="gemini-3-flash-preview:cloud",
    api_key="...",  # required for the cloud endpoint
)

# Annotate a range (coroutine)
results = await engine.annotate_range(0xFC0000, 0xFC1000)

# Apply to the disassembler; returns (applied, skipped)
applied, skipped = engine.apply_results(results, disasm)
print(f"Applied {applied} annotations ({skipped} skipped)")

# Persist to ~/.romiigs/ai_annotations/
path = engine.save_results(results)
```

## See Also

- [GSToolbox Roadmap](GSTOOLBOX_ROADMAP.md) — Phase 8A "Annotation Integration"
- [Annotation Visual Spec](ANNOTATION_VISUAL_SPEC.md) — how annotations render in the views
- [Region Detection](REGION_DETECTION.md) — CODE vs DATA classification that gates annotation
- [Toolbox Documentation](../../../docs/api/toolbox/INDEX.md) — the reference corpus supplied as annotation context
