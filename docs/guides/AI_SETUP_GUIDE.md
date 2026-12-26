# AI Annotation Setup Guide

This guide explains how to configure romiigs's AI-assisted annotation feature, which
drives a large-language model through [Ollama](https://ollama.com) to generate
human-readable comments for 65816 Apple IIGS ROM disassembly.

The model is **configurable**. The shipped default is `gemini-3-flash-preview:cloud` —
an Ollama *cloud* model proxied through your local Ollama daemon — but any Ollama-served
model (local or cloud) can be selected in the configuration dialog
(`core/ai_annotation.py`, `AnnotationEngine`).

## Overview

romiigs's AI annotation system:
- Generates contextual comments explaining *why* code exists, not just *what* it does.
- Feeds the model rich, **verified** context — I/O-register names, decoded toolbox
  calls, and processor-mode state — marked as `[KNOWN: …]` facts the model must not
  contradict, so it annotates against ground truth rather than guessing.
- Chunks code at function boundaries (RTS / RTL / RTI) so each request stays coherent.
- Stores annotations per-ROM (keyed by MD5 checksum) for persistence, with resumable
  session checkpoints plus block-level and bank-level caches that reuse work across
  identical code blocks and identical banks shared between ROMs.
- Supports a review workflow: accept, edit, or reject each annotation.

## Architecture

### AI Annotation Pipeline

The feature spans three layers — the romiigs UI, the `AnnotationEngine` core, and the
Ollama backend that serves the model:

```
romiigs UI    (menu: Tools ▸ AI Annotation ▸ …)
  ┌ Disasm view ─ select range ─▶ triggers annotation
  ├ Annotation panel ─ progress / status / config
  └ Review dialog ─ accept / edit / reject per line
                     │  (selection)                    ▲  (results)
                     ▼                                 │
────────────────────────────────────────────────────────────────────────────
AnnotationEngine    (core/ai_annotation.py)
     ┌────────┐   ┌──────────────┐   ┌────────────┐   ┌────────────────────┐
     │1. chunk│─▶ │2. build      │─▶ │3. call     │─▶ │4. parse + validate │
     │ (fn-   │   │   prompt     │   │   Ollama   │   │   (ResponseParser, │
     │  aware)│   │(PromptBuilder)│  │(async, ≤3  │   │    validators)     │
     └────────┘   └──────────────┘   │ concurrent)│   └────────────────────┘
                                     └────────────┘             │
  supporting modules: PromptBuilder · ResponseParser ·          │
    AnnotationStore · ai_semantic_validator · soft_switch_reference
                     │                                          ▼
────────────────────────────────────────────────────────────────────────────
Ollama backend   (http://localhost:11434 — local daemon)
     • local daemon serves a locally-pulled model fully offline, OR
       proxies a ":cloud" model to Ollama Cloud (requires sign-in / API key)
     • Model: configurable; default = gemini-3-flash-preview:cloud
     • chat(system + user, format="json") ─▶
         { annotations, section_headers, file_header,
           block_summary, function_description, confidence }
```

Request/response schema (one chunk):

```
Input (chat messages)                    Output (strict JSON, format="json")
─────────────────────                    ───────────────────────────────────
System prompt:                           {
  • 65816 architecture reference           "annotations": {
  • Apple IIGS $C0xx I/O map                 "FC0000": "Enter native mode …",
  • Annotation quality guidelines            "FC0002": "Save caller's A …"
  • Few-shot examples                      },
User prompt:                               "section_headers": { "FC0000": "…" },
  • Disassembly for the chunk              "file_header": "MEMORY MANAGER …",
  • Context: 8 before / 4 after            "block_summary": "1-2 sentences …",
  • Known symbols (±256 bytes)             "function_description": "1 sentence",
  • [KNOWN: …] verified facts              "confidence": 0.85
                                         }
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
        │                     │ 2. Get 8-before / 4-after context│
        │                     │ 3. Lookup known symbols nearby   │
        │                     │ 4. Build prompt with context     │
        │                     │ 5. Call Ollama async (≤3 at once)│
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
        └───▶ Store in ~/.romiigs/ai_annotations/{md5_checksum}.json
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

Chunking Rules (AnnotationEngine constants):
1. Split at RTS ($60) / RTL ($6B) / RTI ($40)     [RTS/RTL/RTI_OPCODE]
2. Cap at 64 instructions per chunk               [MAX_INSTRUCTIONS_PER_CHUNK]
3. Skip chunks that heuristically look like DATA  [_detect_likely_data]
4. Attach 8 instructions of leading context and 4 of trailing context
```

## Prerequisites

### Software Requirements

1. **Python 3.10+** with romiigs installed.
2. **Ollama** — a local daemon (for local models, or to proxy Ollama Cloud models) or,
   at minimum, an Ollama account for cloud-only use.
3. The optional `ollama` Python package (installed by the `[ai]` extra — see below).

### Hardware Requirements

Requirements depend on **where the model runs**, which the model name decides:

| Mode | What it needs |
|------|---------------|
| **Cloud** (the default `…:cloud` model) | Any machine that runs romiigs, an internet connection, and an Ollama account / API key. No local GPU. |
| **Fully local** (a model you pull yourself) | A GPU sized to the model you choose (VRAM, system RAM, and disk for weights all scale with that model). Runs offline and keeps ROM data private. |

romiigs does not require any particular model; pick one that fits your hardware and
privacy needs and enter its name in the configuration dialog.

## Installation

### Step 1: Install the Ollama Python Package

The `ollama` package is an optional dependency, declared as the `[ai]` extra in
`apps/romiigs/pyproject.toml`:

```bash
pip install romiigs[ai]
```

Or install it separately:

```bash
pip install "ollama>=0.4.0"
```

### Step 2: Install Ollama

**Windows:** download and run the installer from https://ollama.com/download

**macOS:**
```bash
brew install ollama
```

**Linux:**
```bash
curl -fsSL https://ollama.com/install.sh | sh
```

### Step 3: Make a Model Available

**Default (cloud model).** `gemini-3-flash-preview:cloud` runs on Ollama Cloud; the
local daemon proxies to it. Authenticate the daemon to Ollama Cloud — either sign in on
the CLI:

```bash
ollama signin
```

or enter an Ollama API key in romiigs's **Configure Ollama…** dialog (see below). No
local weights are downloaded for a cloud model.

**Fully local alternative.** To run offline, pull any Ollama model you want and set its
name in the dialog instead of the cloud default:

```bash
ollama pull <model-name>
```

### Step 4: Start the Ollama Server

```bash
ollama serve
```

The daemon listens on `http://localhost:11434` by default and serves both local and
(when signed in) cloud models.

## Configuration in romiigs

### Using the Configuration Dialog

1. Open romiigs.
2. Go to **Tools ▸ AI Annotation ▸ Configure Ollama…**.
3. Set the fields:

| Field | Meaning | Default |
|-------|---------|---------|
| Host | Ollama daemon URL | `http://localhost:11434` |
| Model | Any Ollama model name | `gemini-3-flash-preview:cloud` |
| API Key | Bearer token for cloud models; blank for local | *(empty)* |
| Min confidence | Skip annotations scoring below this | `0.50` |
| Review threshold | Below this, annotations are flagged `[?]` for review | `0.70` |

4. Click **Test Connection** to verify the daemon is reachable and list available models.
5. Click **OK** to save.

### Configuration File

Non-secret settings are persisted to `~/.romiigs/ai_config.json` as a flat object:

```json
{
  "host": "http://localhost:11434",
  "model": "gemini-3-flash-preview:cloud",
  "min_confidence": 0.5,
  "low_confidence_threshold": 0.7
}
```

> **Security note:** the API key is deliberately **not** written to disk
> (`OllamaConfigDialog.save_config_to_disk` strips it). Re-enter it in the dialog
> each session when using a cloud model.

romiigs does **not** read AI settings from environment variables — configure everything
through the dialog / `ai_config.json`.

## Using AI Annotation

All commands live under the **Tools ▸ AI Annotation** submenu.

### Annotating a Selection

1. In the disassembly view, select a range of code (click-drag, or Shift+click).
2. Choose **Tools ▸ AI Annotation ▸ Annotate Selection…** (or press `Ctrl+Shift+A`).
3. Watch progress in the Annotation panel.
4. Review the generated annotations in the dialog.

### Annotating a Component

1. Choose **Tools ▸ AI Annotation ▸ Annotate Component…**.
2. Select a known component (e.g. Memory Manager) from the dropdown.
3. The component's full address range is annotated.

### Annotating the Full ROM

1. Choose **Tools ▸ AI Annotation ▸ Annotate Full ROM…**.
2. Confirm the operation (it can be time-consuming — see [Performance](#performance-estimates)).
3. Every region classified as CODE is annotated.

### Reviewing Annotations

The Review dialog displays:

| Column | Description |
|--------|-------------|
| Address | ROM address (`$XXXXXX`) |
| Conf | Model confidence for the row (low-confidence rows are highlighted) |
| Instruction | Mnemonic and operand (e.g. `LDA #$00`) |
| AI Comment | Generated annotation |
| Action | Accept / Edit / Reject |

- **Accept** applies the comment (marked `source="ai"`).
- **Edit** opens an editor to revise the comment, then applies the edited text.
- **Reject** discards it.
- **Accept All** / **Reject All** act on every row at once.

Annotations whose confidence falls below the review threshold are still applied but are
prefixed with a `[?]` marker and tagged `source="ai_low_confidence"` so you can spot
them in the disassembly view.

### Loading Saved Annotations

Annotations are saved per-ROM by MD5 checksum:

1. Load the same ROM file.
2. Choose **Tools ▸ AI Annotation ▸ Load Saved AI Annotations**.
3. Previously accepted annotations are restored.

Storage location: `~/.romiigs/ai_annotations/{md5_checksum}.json`

### Reusing Work: Sessions, Checkpoints & Caching

Large annotation runs are resumable and cached:

- **Session checkpoints** — `annotate_range` writes a `SessionCheckpoint` roughly every
  10% of chunks to `~/.romiigs/ai_annotations/checkpoints/{session_id}.json`. An
  interrupted run can be resumed (`resume_session_id`) instead of restarting.
- **Block-hash cache** — each chunk is hashed (MD5 of its bytes); if the same bytes were
  annotated before with the same model, the cached result is reused instead of calling
  the model again.
- **Bank-level cache** — annotations can be stored with bank-relative offsets under
  `~/.romiigs/ai_annotations/banks/`, so identical banks shared between ROMs reuse the
  same comments. Inspect it via **Tools ▸ AI Annotation ▸ View Bank Cache Info…**.

## Annotation Quality

### How the Model Is Steered

The system prompt (`core/ai_prompt_builder.py`) asks for **academically detailed**
annotations that teach the reader — explicitly favouring educational value over brevity.
Its guidelines are:

1. **Explain purpose and reasoning** — *"Load tool number from caller's stack frame —
   toolbox uses a stack-based calling convention"*, not *"Load accumulator with $04"*.
2. **Provide hardware context** — name registers, e.g. *"Set border color via
   BORDERCOLOR ($C034)"* rather than *"Store to $C034"*.
3. **Explain architectural decisions** — e.g. *"REP #$30 enables 16-bit A and X/Y — the
   65816's key advantage over the 6502"*, *"JSL $E10000 invokes the toolbox dispatcher"*.
4. **Note compatibility considerations** — bank-0 stack, direct page vs. zero page, etc.
5. **Reference historical context when relevant** — Ensoniq DOC, IWM, Tool Locator
   lineage.
6. **Explain conditionals and error handling** — carry-flag error signalling, NULL-handle
   branches.
7. **Be thorough but focused** — each comment should teach something; include register
   state notes when the processor mode changes.

The model must reply with **strict JSON** (`format="json"`) carrying `annotations`,
`section_headers`, `file_header`, `block_summary`, `function_description`, and a
`confidence` score.

### Context Provided to the Model

Each request includes:

- **System prompt** — 65816 architecture reference, the Apple IIGS `$C0xx` I/O map,
  quality guidelines, and few-shot examples.
- **Component info** — name and description, when the range maps to a known component.
- **Surrounding context** — 8 preceding and 4 following instructions.
- **Known symbols** — labels within ±256 bytes of the target range.
- **Region types** — whether nearby areas are CODE, DATA, etc.

### Auto-Comment Integration (`[KNOWN: …]` facts)

The disassembler's own auto-comments are injected into the prompt as `[KNOWN: …]`
**verified facts the model must not contradict**:

| Auto-comment source | Example `[KNOWN: …]` fact | How it helps |
|---------------------|---------------------------|--------------|
| `auto_io` | `[KNOWN: CYAREG - Config register]` | Prevents soft-switch name confusion (e.g. calling `$C036` "speaker" when it is CYAREG). |
| `auto_toolbox` | `[KNOWN: Toolbox: Memory Manager: NewHandle]` | Gives the model exact tool/function names. |
| `auto_mode` | `[KNOWN: 16-bit mode (A, X/Y)]` | Tells the model current register width for operand analysis. |
| `auto_idiom` / `auto_pattern` | `[KNOWN: Bank switch: save DBR, set DBR=PBR]` | Explains standard 65816 idioms the model might not recognise. |

These sources (`_AUTHORITATIVE_SOURCES` in `ai_prompt_builder.py`) are passed as facts
the model is told never to override.

### Reliability & Validation

Responses are validated before anything reaches the disassembly:

- **Address validation** — annotations for addresses outside the chunk's scope are
  dropped. If more than ~10% of the model's output was out-of-scope (hallucinated), the
  chunk's confidence is scaled down proportionally and a warning is logged.
- **I/O-reference correction** — `soft_switch_reference` catches common LLM mislabels
  (e.g. `$C036` called "speaker" — it is CYAREG) and lowers confidence by ×0.8.
- **Semantic validation** — `ai_semantic_validator` scores annotation quality and scales
  confidence by that score.
- **Confidence thresholds** — `apply_results` skips anything below **Min confidence**
  (default 0.5); anything below the **Review threshold** (default 0.7) is applied with a
  `[?]` prefix.

### Improving Annotation Quality

1. **Load ROM definitions first** — gives component boundaries and symbols.
2. **Use listing files** — imports existing symbols and comments.
3. **Annotate functions, not arbitrary ranges** — function boundaries improve context.
4. **Review and edit** — human review captures the best comments.
5. **Keep RegionMap accurate** — correct CODE/DATA classification stops the engine from
   trying to annotate data (it also self-skips likely-data chunks).

## Troubleshooting

### "Connection refused"

**Cause:** the Ollama daemon is not running.

**Fix:**
```bash
ollama serve
```

### "Model not found"

**Cause:** the configured model is not available (not pulled locally, or you are not
signed in for a cloud model).

**Fix:** for a local model, `ollama pull <model-name>`; for the cloud default, run
`ollama signin` or supply an API key in the dialog.

### Out of Memory (local inference)

**Cause:** the chosen local model does not fit in VRAM.

**Fix:** pick a smaller / more heavily quantized local model, or switch to the cloud
default (`gemini-3-flash-preview:cloud`), and update the model name in the configuration
dialog.

### Slow Annotation

Throughput depends on the model and on whether it runs locally or via Ollama Cloud.

**Options:**
- Use a cloud model for higher throughput without local GPU cost.
- Annotate smaller selections.
- Use a smaller / quantized local model.

### API Key Invalid (cloud)

**Cause:** an incorrect or expired key.

**Fix:**
1. Sign in at https://ollama.com and generate a new key.
2. Enter it in the **Configure Ollama…** dialog (it is not persisted, so re-enter it each
   session).

### Annotations Seem Incorrect

**Causes:** model hallucination, insufficient context, or data mistaken for code.

**Fixes:**
1. Reject bad annotations in the Review dialog.
2. Ensure RegionMap correctly separates CODE and DATA.
3. Annotate larger, function-aligned ranges for more context.

## Performance Estimates

Times are **illustrative** and depend heavily on the chosen model, quantization, and
whether it runs locally or via Ollama Cloud.

| Scope | Instructions | Approx. time |
|-------|-------------|--------------|
| Selection (one chunk) | ≤ 64 | seconds |
| Function | 100–500 | tens of seconds to a few minutes |
| Component | 1K–10K | minutes |
| Full ROM (256 KB) | ~50K CODE | tens of minutes to hours |

Cloud models are generally faster than local inference on a modest GPU; the block-hash
and bank caches make repeat runs much cheaper.

## Advanced Configuration

### Programmatic Usage

```python
import asyncio
from romiigs.core.ai_annotation import AnnotationEngine

engine = AnnotationEngine(
    ollama_host="http://localhost:11434",
    rom_data=rom_bytes,
    base_address=0xFC0000,
    disassembler=disasm,
    rom_checksum=md5_hex,               # enables caching + checkpoints
    model="gemini-3-flash-preview:cloud",
)

# Annotate a range (annotate_range is async).
results = asyncio.run(engine.annotate_range(0xFC0000, 0xFC1000))

# Apply to the disassembler — returns (applied, skipped).
applied, skipped = engine.apply_results(results, disasm)
print(f"Applied {applied}, skipped {skipped}")

# Persist for later; returns the JSON path under ~/.romiigs/ai_annotations/.
path = engine.save_results(results)
```

Key engine constants (all in `AnnotationEngine`): `MAX_INSTRUCTIONS_PER_CHUNK = 64`,
`CONTEXT_INSTRUCTIONS_BEFORE = 8`, `CONTEXT_INSTRUCTIONS_AFTER = 4`,
`MAX_CONCURRENT_REQUESTS = 3`, `DEFAULT_MIN_CONFIDENCE = 0.5`,
`LOW_CONFIDENCE_THRESHOLD = 0.7`.

## See Also

- [Apple IIGS Toolbox Reference](../api/toolbox/INDEX.md) — the toolbox component and
  function reference the prompt builder loads (via `DocsLoader`) to enrich each request
  with tool names, descriptions, and example annotations. (The `[KNOWN: Toolbox: …]`
  facts themselves come from the disassembler's `auto_toolbox` auto-comments, not this
  reference — see the *Auto-Comment Integration* section above.)
- [romiigs Troubleshooting Guide](TROUBLESHOOTING.md) — broader romiigs issues,
  including an AI Annotation section.
