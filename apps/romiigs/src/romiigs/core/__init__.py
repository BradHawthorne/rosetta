"""Core ROM handling modules."""

from .rom_file import (
    RomFile, RomType, BankId, Bank,
    Rom5Metadata, Rom5ToolEntry, CpuVectors,
    ROM5_SIGNATURE,
)
from .component import Component, ComponentId, KNOWN_COMPONENTS
from .disasm import Disassembler, DisasmLine
from .annotations import (
    AnnotationLoader, RomAnnotations, ComponentSignature,
    EntryPointDef, InlineAnnotation, validate_rom_against_annotations
)
from .lst_parser import (
    ListingFormat, LstSymbol, LstParseResult,
    parse_listing, parse_listing_file, detect_format,
)
from .diff_engine import (
    DiffEngine, DiffSummary, DiffRegion, DiffByte, DiffType,
    generate_diff_markdown, get_component_at
)
from .rom_definitions import (
    RomDefinition, RomDefinitionLoader, ComponentDef, BankDefinition,
    EntryPointDef as RomEntryPointDef, SignatureDef, VectorsDef, FunctionDef
)
from .region_map import RegionType, RegionSource, Region, RegionMap
from .detection_engine import DetectionEngine
from .detectors.base import BaseDetector
from .region_storage import RegionStorage
from .region_loader import RegionLoader
from .structure_defs import FieldDef, StructureDef, KNOWN_STRUCTURES
from .ai_response_parser import ResponseParser, ParsedResponse
from .ai_prompt_builder import PromptBuilder, AnnotationContext
from .ai_annotation_storage import AnnotationStore, StoredAnnotationSet
from .ai_docs_loader import (
    DocsLoader,
    ToolboxDocumentation as AiToolboxDocumentation,
    DocumentedFunction,
    DocumentedDataStructure, get_docs_loader,
)
from .ai_context_analyzer import (
    ContextAnalyzer, AnalyzedContext, ProcessorState,
    ToolboxCall, StackParameter, HardwareAccess, CodePattern,
    analyze_code_context,
)
from .ai_context_enhancer import (
    ContextEnhancer, EnhancedContext, CallGraphContext,
    StructureAccess, UserFeedback, UserFeedbackStore,
    CallGraphAnalyzer, StructureAccessDetector,
)
from .ai_semantic_validator import (
    SemanticValidator, ValidationIssue, ValidationResult as SemanticValidationResult,
    CrossAnnotationValidator, validate_annotations as validate_annotation_semantics,
)
from .ai_annotation import (
    AnnotationEngine, AnnotationRequest, AnnotationScope,
    AnnotationProgress, AnnotationResult, SessionCheckpoint,
)
from .compression import (
    CompressionType, CompressionResult, CompressionEngine,
    RLECompressor, LZ4Compressor,
)
from .rom_packer import (
    ToolTier, ToolRequirement, TOOL_REQUIREMENTS,
    ComponentPlan, PackedRomLayout, PackerProgress, RomPacker,
    ExtendedBankInfo,
)
from .openrom_gs import (
    ChipType, ChipSetType, ChipConfig, ChipSetConfig,
    OpenRomConfig, ExportResult, OpenRomExporter,
    OpenRomGsProject, find_openrom_gs_project,
)
from .toolbox_md_parser import (
    ToolboxMdParser,
    ToolboxDocumentation,  # canonical name — the MD-parser variant
    ToolboxEntryPoint,
    FunctionSignature, FunctionParameter, DataStructureDef,
    DataStructureField, ErrorCode, SourceMapping, MemoryRegion,
    load_toolbox_annotations,
)
from .roundtrip_validator import (
    RoundTripValidator, ValidationResult, ValidationIssue,
    ValidationStatus, validate_rom,
)
from .patch_engine import (
    PatchEngine, Patch, PatchRecord, PatchFormat,
    create_patch_from_files,
)
from .rom_variant import (
    RomVariant, ComponentSelection, BankConfig, VariantType,
    VariantBuilder, get_template, VARIANT_TEMPLATES,
    create_variant_from_rom,
)
from .source_manager import (
    SourceManager, DownloadProgress, get_source_manager,
    ensure_source_available, ARCHIVE_URL,
)
from .rom_downloader import (
    RomDownloader, RomVersion, RomInfo, AVAILABLE_ROMS,
    get_rom_downloader, DownloadProgress as RomDownloadProgress,
)
from .firmware_build import (
    FirmwareBuildResult, DEFAULT_FIRMWARE_SRC,
    build_bank_image, assemble_firmware_rom, validate_firmware_rom,
    make_validation_view, tools_available as firmware_tools_available,
)

__all__ = [
    "RomFile",
    "RomType",
    "BankId",
    "Bank",
    "Rom5Metadata",
    "Rom5ToolEntry",
    "CpuVectors",
    "ROM5_SIGNATURE",
    "Component",
    "ComponentId",
    "KNOWN_COMPONENTS",
    "Disassembler",
    "DisasmLine",
    "AnnotationLoader",
    "RomAnnotations",
    "ComponentSignature",
    "EntryPointDef",
    "InlineAnnotation",
    "validate_rom_against_annotations",
    "ListingFormat",
    "LstSymbol",
    "LstParseResult",
    "parse_listing",
    "parse_listing_file",
    "detect_format",
    "DiffEngine",
    "DiffSummary",
    "DiffRegion",
    "DiffByte",
    "DiffType",
    "generate_diff_markdown",
    "get_component_at",
    "RomDefinition",
    "RomDefinitionLoader",
    "ComponentDef",
    "BankDefinition",
    "RomEntryPointDef",
    "SignatureDef",
    "VectorsDef",
    "FunctionDef",
    "RegionType",
    "RegionSource",
    "Region",
    "RegionMap",
    "DetectionEngine",
    "BaseDetector",
    "RegionStorage",
    "RegionLoader",
    "FieldDef",
    "StructureDef",
    "KNOWN_STRUCTURES",
    # AI Annotation
    "ResponseParser",
    "ParsedResponse",
    "PromptBuilder",
    "AnnotationContext",
    "AnnotationStore",
    "StoredAnnotationSet",
    # Documentation Loader
    "DocsLoader",
    # AiToolboxDocumentation is the AI-docs-loader variant (separate
    # from the canonical ToolboxDocumentation exported by
    # toolbox_md_parser below).  The two types carry different field
    # sets; aliasing them to distinct public names prevents silent
    # import-order shadowing and lets isinstance() checks behave
    # correctly across modules.
    "AiToolboxDocumentation",
    "DocumentedFunction",
    "DocumentedDataStructure",
    "get_docs_loader",
    # Context Analyzer
    "ContextAnalyzer",
    "AnalyzedContext",
    "ProcessorState",
    "ToolboxCall",
    "StackParameter",
    "HardwareAccess",
    "CodePattern",
    "analyze_code_context",
    # Context Enhancer
    "ContextEnhancer",
    "EnhancedContext",
    "CallGraphContext",
    "StructureAccess",
    "UserFeedback",
    "UserFeedbackStore",
    "CallGraphAnalyzer",
    "StructureAccessDetector",
    # Semantic Validator
    "SemanticValidator",
    "CrossAnnotationValidator",
    "ValidationIssue",
    "SemanticValidationResult",
    "validate_annotation_semantics",
    # Annotation Engine
    "AnnotationEngine",
    "AnnotationRequest",
    "AnnotationScope",
    "AnnotationProgress",
    "AnnotationResult",
    "SessionCheckpoint",
    # Compression
    "CompressionType",
    "CompressionResult",
    "CompressionEngine",
    "RLECompressor",
    "LZ4Compressor",
    # ROM Packer
    "ToolTier",
    "ToolRequirement",
    "TOOL_REQUIREMENTS",
    "ComponentPlan",
    "PackedRomLayout",
    "PackerProgress",
    "RomPacker",
    "ExtendedBankInfo",
    # OpenROM-GS Integration
    "ChipType",
    "ChipSetType",
    "ChipConfig",
    "ChipSetConfig",
    "OpenRomConfig",
    "ExportResult",
    "OpenRomExporter",
    "OpenRomGsProject",
    "find_openrom_gs_project",
    # Toolbox MD Parser
    "ToolboxMdParser",
    "ToolboxDocumentation",
    "ToolboxEntryPoint",
    "FunctionSignature",
    "FunctionParameter",
    "DataStructureDef",
    "DataStructureField",
    "ErrorCode",
    "SourceMapping",
    "MemoryRegion",
    "load_toolbox_annotations",
    # Round-Trip Validation
    "RoundTripValidator",
    "ValidationResult",
    "ValidationIssue",
    "ValidationStatus",
    "validate_rom",
    # Patch Engine
    "PatchEngine",
    "Patch",
    "PatchRecord",
    "PatchFormat",
    "create_patch_from_files",
    # ROM Variants
    "RomVariant",
    "ComponentSelection",
    "BankConfig",
    "VariantType",
    "VariantBuilder",
    "get_template",
    "VARIANT_TEMPLATES",
    "create_variant_from_rom",
    # Plain-ROM firmware build (Phase 2, step 7)
    "FirmwareBuildResult",
    "DEFAULT_FIRMWARE_SRC",
    "build_bank_image",
    "assemble_firmware_rom",
    "validate_firmware_rom",
    "make_validation_view",
    "firmware_tools_available",
]
