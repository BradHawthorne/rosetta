# Rosetta VS Code Extension

**Last reviewed:** July 14, 2026

This directory contains the Visual Studio Code extension for **Rosetta 65816 assembly**
(MPW/ORCA-M-compatible syntax). It contributes a `mpw-asm` language with a TextMate
grammar for syntax highlighting and wires the editor to the `lspiigs` language server for
diagnostics and code intelligence.

## Features

- **Syntax highlighting** — a TextMate grammar (scope `source.asm.mpw`,
  `syntaxes/mpw-asm.tmLanguage.json`) that classifies MPW/ORCA-M-compatible 65816 source.
  Its declared token classes are comments, string/number literals, registers, opcodes,
  directives, macros, and labels, covering the ext32 (extended 32-bit ISA) dialect.
- **Language-server integration** — on opening an `mpw-asm` file the extension launches
  `lspiigs` over stdio and surfaces its diagnostics and code intelligence in the editor.
- **File associations** — `.s`, `.asm`, `.i`, and `.macros` map to the `mpw-asm` language
  (activation event `onLanguage:mpw-asm`).

## Settings

| Setting | Default | Purpose |
| --- | --- | --- |
| `rosetta.lsp.serverPath` | `lspiigs` | Path to the `lspiigs` executable (resolved on `PATH` by default). |
| `rosetta.lsp.args` | `[]` | Additional arguments passed to `lspiigs`. |

## Language-server wiring

```
 VS Code editor
   │  ▲
   │  │  vscode-languageclient (stdio)
   ▼  │
 extension.js
   │  ▲
   │  │  LSP over stdio
   ▼  │
 lspiigs  ──►  diagnostics / completions / hovers
```

The client is created in `extension.js` from the `rosetta.lsp.serverPath` /
`rosetta.lsp.args` settings; the server binary is the `lspiigs` tool built from
`apps/lspiigs/`.

## Installation

1. Copy this `vscode-rosetta` folder into your VS Code extensions directory
   (`~/.vscode/extensions/` or `%USERPROFILE%\.vscode\extensions\`).
2. Run `npm install` inside the folder to fetch the `vscode-languageclient` dependency.
3. Ensure `lspiigs` is on your `PATH`, or set `rosetta.lsp.serverPath` in VS Code settings.
4. Restart VS Code and open any `.s` file.

Alternatively, package the extension with `vsce package`.
