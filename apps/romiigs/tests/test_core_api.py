"""Public-surface contract tests for romiigs.core.

Locks in invariants about what names `romiigs.core` exports so future
refactors don't silently break downstream users.  Right now the main
thing we defend here is the resolution of the `ToolboxDocumentation`
name — there are two classes with that shadow name in the package
(one in ai_docs_loader, one in toolbox_md_parser), and the Phase 5.4
remediation aliased them to distinct public names to avoid
import-order-dependent shadowing.
"""

import romiigs.core as core
import romiigs.core.ai_docs_loader as ai_loader_mod
import romiigs.core.toolbox_md_parser as md_parser_mod


class TestToolboxDocumentationNameResolution:
    """The two ToolboxDocumentation classes must be exposed under
    distinct public names at `romiigs.core`:

      * ToolboxDocumentation  → the MD-parser variant (canonical)
      * AiToolboxDocumentation → the AI-docs-loader variant
    """

    def test_canonical_toolboxdocumentation_is_md_parser_variant(self):
        assert core.ToolboxDocumentation is md_parser_mod.ToolboxDocumentation

    def test_ai_variant_exposed_under_distinct_name(self):
        assert hasattr(core, "AiToolboxDocumentation"), (
            "AiToolboxDocumentation alias missing from romiigs.core"
        )
        assert core.AiToolboxDocumentation is ai_loader_mod.ToolboxDocumentation

    def test_the_two_classes_are_not_the_same(self):
        """Sanity — if these ever become the same type we can drop
        the aliasing entirely.  Until then they're distinct."""
        assert core.ToolboxDocumentation is not core.AiToolboxDocumentation

    def test_both_names_in_public_all(self):
        assert "ToolboxDocumentation" in core.__all__
        assert "AiToolboxDocumentation" in core.__all__
