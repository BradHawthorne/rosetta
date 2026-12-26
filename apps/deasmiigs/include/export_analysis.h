/*
 * export_analysis.h - Comprehensive analysis export to JSON
 *
 * Exports all computed analysis data from disasm_context_t as a single
 * structured JSON file. This is the bridge between the C analysis engine
 * and downstream Python tools (generate_report.py, etc.).
 *
 * Copyright (c) 2026 Brad Hawthorne <brad@aii.gs>. MIT License.
 */

#ifndef EXPORT_ANALYSIS_H
#define EXPORT_ANALYSIS_H

#include <stdbool.h>

/* Forward declaration */
struct disasm_context_s;

/**
 * Export complete analysis results to a JSON file.
 *
 * Serializes all computed analysis data from the disassembler context:
 *   meta, quality, memory_map, functions, call_graph, loops,
 *   patterns, strings, data_structures, equates, hardware,
 *   call_sites, cross_references
 *
 * @param ctx       Disassembler context (after full analysis pipeline)
 * @param filename  Output JSON file path
 * @return          true on success, false on error
 */
bool export_analysis_json(const struct disasm_context_s *ctx, const char *filename);

#endif /* EXPORT_ANALYSIS_H */
