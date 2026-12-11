#!/usr/bin/env python3

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass
from pathlib import Path


SCANNED_SUFFIXES = {".h", ".hpp", ".cpp", ".cc", ".cxx"}


@dataclass(frozen=True)
class TracePattern:
    id: str
    description: str
    regex: re.Pattern[str]


TRACE_PATTERNS = [
    TracePattern(
        "experimental-map-path",
        "experimental PrimeStruct map backing path",
        re.compile(r'/?std/collections/experimental_map(?:/|")'),
    ),
    TracePattern(
        "map-backing-type-symbol",
        "PrimeStruct Map__ backing type symbol",
        re.compile(r"\bMap__"),
    ),
    TracePattern(
        "entry-backing-type-symbol",
        "PrimeStruct Entry__ backing type symbol",
        re.compile(r"\bEntry__"),
    ),
    TracePattern(
        "map-type-text",
        "PrimeStruct Map<K, V> surface type spelling",
        re.compile(r"\bMap<"),
    ),
]


# TODO-4472 installs a decaying inventory gate before TODO-4464 broadens this
# coverage into the final zero C++ map-surface audit. Entries are maximum
# allowed counts, so deleting residue does not require touching the audit;
# adding new backing residue does.
ALLOWED_MAX_COUNTS: dict[tuple[str, str], int] = {
    ("compiler/ir/src/IrPrinterHelpers.cpp", "experimental-map-path"): 4,
    ("compiler/ir/src/IrPrinterHelpers.cpp", "map-backing-type-symbol"): 2,
    ("compiler/ir/lowerer/access/IrLowererAccessTargetResolution.cpp", "experimental-map-path"): 5,
    ("compiler/ir/lowerer/access/IrLowererAccessTargetResolution.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/bindings/IrLowererBindingTypeHelpers.cpp", "experimental-map-path"): 4,
    ("compiler/ir/lowerer/bindings/IrLowererBindingTypeHelpers.cpp", "map-backing-type-symbol"): 2,
    ("compiler/ir/lowerer/calls/IrLowererCallHelpers.cpp", "experimental-map-path"): 4,
    ("compiler/ir/lowerer/calls/IrLowererCallHelpers.cpp", "map-backing-type-symbol"): 2,
    ("compiler/ir/lowerer/inline/IrLowererInlineCallContextHelpers.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/inline/IrLowererInlineCallContextHelpers.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/inline/IrLowererInlinePackedArgs.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/inline/IrLowererInlinePackedArgs.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/inline/IrLowererInlineParamHelpers.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/inline/IrLowererInlineParamHelpers.cpp", "map-backing-type-symbol"): 1,
    (
        "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.h",
        "entry-backing-type-symbol",
    ): 1,
    (
        "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.h",
        "experimental-map-path",
    ): 4,
    (
        "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.h",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/ir/lowerer/flow/IrLowererLowerEmitExprTryHelpers.h", "experimental-map-path"): 1,
    ("compiler/ir/lowerer/flow/IrLowererLowerEmitExprTryHelpers.h", "map-backing-type-symbol"): 1,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceBaseKindHelpers.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceBaseKindHelpers.cpp",
        "map-backing-type-symbol",
    ): 1,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceDispatchSetup.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceDispatchSetup.cpp",
        "map-backing-type-symbol",
    ): 1,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceFallbackSetup.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/ir/lowerer/inference/IrLowererLowerInferenceFallbackSetup.cpp",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/ir/lowerer/inline/IrLowererLowerInlineCalls.h", "experimental-map-path"): 4,
    ("compiler/ir/lowerer/inline/IrLowererLowerInlineCalls.h", "map-backing-type-symbol"): 1,
    (
        "compiler/ir/lowerer/operators/IrLowererOperatorCollectionMutationHelpers.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/ir/lowerer/operators/IrLowererOperatorCollectionMutationHelpers.cpp",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/ir/lowerer/results/IrLowererPackedResultHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/ir/lowerer/results/IrLowererResultMetadataHelpers.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/results/IrLowererResultMetadataHelpers.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/inference/IrLowererSetupTypeCollectionHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/ir/lowerer/inference/IrLowererSetupTypeCollectionHelpers.cpp", "map-backing-type-symbol"): 1,
    (
        "compiler/ir/lowerer/inference/IrLowererSetupTypeDeclaredCollectionInference.cpp",
        "experimental-map-path",
    ): 4,
    (
        "compiler/ir/lowerer/inference/IrLowererSetupTypeDeclaredCollectionInference.cpp",
        "map-backing-type-symbol",
    ): 2,
    (
        "compiler/ir/lowerer/inference/IrLowererSetupTypeMethodCallResolution.cpp",
        "experimental-map-path",
    ): 1,
    (
        "compiler/ir/lowerer/inference/IrLowererSetupTypeMethodTargetHelpers.cpp",
        "experimental-map-path",
    ): 2,
    ("compiler/ir/lowerer/inference/IrLowererSetupTypeMethodTargetHelpers.cpp", "map-type-text"): 2,
    ("compiler/ir/lowerer/statements/IrLowererStatementBindingHelpers.cpp", "experimental-map-path"): 3,
    ("compiler/ir/lowerer/statements/IrLowererStatementBindingHelpers.cpp", "map-backing-type-symbol"): 3,
    (
        "compiler/ir/lowerer/statements/IrLowererStatementBindingTypeMetadata.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/ir/lowerer/statements/IrLowererStatementBindingTypeMetadata.cpp",
        "map-backing-type-symbol",
    ): 2,
    ("compiler/ir/lowerer/statements/IrLowererStatementCallEmission.cpp", "experimental-map-path"): 7,
    ("compiler/ir/lowerer/statements/IrLowererStatementCallEmission.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/structs/IrLowererStructFieldBindingHelpers.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/structs/IrLowererStructFieldBindingHelpers.cpp", "map-backing-type-symbol"): 2,
    ("compiler/ir/lowerer/structs/IrLowererStructLayoutHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/ir/lowerer/structs/IrLowererStructLayoutHelpers.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/structs/IrLowererStructSlotLayoutHelpers.cpp", "experimental-map-path"): 8,
    ("compiler/ir/lowerer/structs/IrLowererStructSlotLayoutHelpers.cpp", "map-backing-type-symbol"): 6,
    ("compiler/ir/lowerer/structs/IrLowererStructTypeHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/ir/lowerer/structs/IrLowererStructTypeHelpers.cpp", "map-backing-type-symbol"): 1,
    ("compiler/ir/lowerer/inference/IrLowererUninitializedStructInference.cpp", "experimental-map-path"): 2,
    ("compiler/ir/lowerer/inference/IrLowererUninitializedStructInference.cpp", "map-backing-type-symbol"): 2,
    ("compiler/sema/src/MapConstructorHelpers.h", "experimental-map-path"): 5,
    ("compiler/sema/src/product/SemanticPublicationBuilders.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/helpers/SemanticsBindingTypeHelpers.cpp", "experimental-map-path"): 6,
    ("compiler/sema/src/helpers/SemanticsBindingTypeHelpers.cpp", "map-backing-type-symbol"): 2,
    ("compiler/sema/src/helpers/SemanticsBuiltinPathHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/sema/src/pipeline/SemanticsValidate.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/pipeline/SemanticsValidate.cpp", "map-type-text"): 1,
    ("compiler/sema/src/definitions/SemanticsValidatorBuildDirectCallBinding.cpp", "experimental-map-path"): 1,
    (
        "compiler/sema/src/definitions/SemanticsValidatorBuildDirectCallBinding.cpp",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/sema/src/definitions/SemanticsValidatorBuildInitializerInference.cpp", "experimental-map-path"): 2,
    (
        "compiler/sema/src/definitions/SemanticsValidatorBuildInitializerInference.cpp",
        "map-backing-type-symbol",
    ): 2,
    (
        "compiler/sema/src/definitions/SemanticsValidatorBuildInitializerInferenceCalls.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/sema/src/definitions/SemanticsValidatorBuildInitializerInferenceCalls.cpp",
        "map-backing-type-symbol",
    ): 2,
    ("compiler/sema/src/definitions/SemanticsValidatorBuildParameters.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/definitions/SemanticsValidatorBuildParameters.cpp", "map-backing-type-symbol"): 1,
    (
        "compiler/sema/src/validator/SemanticsValidatorCollectionHelperRewrites.cpp",
        "experimental-map-path",
    ): 2,
    ("compiler/sema/src/expr/calls/SemanticsValidatorExprArgumentValidation.cpp", "experimental-map-path"): 3,
    (
        "compiler/sema/src/expr/collections/SemanticsValidatorExprArgumentValidationCollections.cpp",
        "experimental-map-path",
    ): 1,
    (
        "compiler/sema/src/expr/collections/SemanticsValidatorExprArgumentValidationCollections.cpp",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/sema/src/expr/calls/SemanticsValidatorExprCallResolution.cpp", "experimental-map-path"): 2,
    (
        "compiler/sema/src/expr/collections/SemanticsValidatorExprCollectionAccessValidation.cpp",
        "experimental-map-path",
    ): 2,
    (
        "compiler/sema/src/SemanticsValidatorExprLateMapAccessBuiltins.cpp",
        "experimental-map-path",
    ): 3,
    (
        "compiler/sema/src/SemanticsValidatorExprLateMapAccessBuiltins.cpp",
        "map-backing-type-symbol",
    ): 1,
    (
        "compiler/sema/src/expr/calls/SemanticsValidatorExprMethodTargetResolution.cpp",
        "experimental-map-path",
    ): 3,
    (
        "compiler/sema/src/expr/calls/SemanticsValidatorExprMethodTargetResolution.cpp",
        "map-backing-type-symbol",
    ): 2,
    (
        "compiler/sema/src/expr/calls/SemanticsValidatorExprPreDispatchDirectCalls.cpp",
        "experimental-map-path",
    ): 2,
    ("compiler/sema/src/expr/calls/SemanticsValidatorExprReceiverPaths.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/expr/calls/SemanticsValidatorExprReceiverPaths.cpp", "map-backing-type-symbol"): 2,
    (
        "compiler/sema/src/inference/collections/SemanticsValidatorInferCollectionCompatibility.cpp",
        "experimental-map-path",
    ): 8,
    (
        "compiler/sema/src/inference/collections/SemanticsValidatorInferCollectionCompatibility.cpp",
        "map-backing-type-symbol",
    ): 2,
    (
        "compiler/sema/src/inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h",
        "experimental-map-path",
    ): 1,
    (
        "compiler/sema/src/inference/collections/SemanticsValidatorInferCollectionReturnInference.cpp",
        "experimental-map-path",
    ): 3,
    (
        "compiler/sema/src/inference/collections/SemanticsValidatorInferCollectionReturnInference.cpp",
        "map-backing-type-symbol",
    ): 2,
    ("compiler/sema/src/inference/collections/SemanticsValidatorInferCollections.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/inference/collections/SemanticsValidatorInferCollections.cpp", "map-backing-type-symbol"): 1,
    ("compiler/sema/src/inference/SemanticsValidatorInferStructReturn.cpp", "experimental-map-path"): 1,
    ("compiler/sema/src/inference/SemanticsValidatorInferStructReturn.cpp", "map-backing-type-symbol"): 1,
    (
        "compiler/sema/src/inference/SemanticsValidatorInferStructReturnHelpers.cpp",
        "experimental-map-path",
    ): 1,
    (
        "compiler/sema/src/inference/SemanticsValidatorInferStructReturnHelpers.cpp",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/sema/src/inference/SemanticsValidatorInferTargetResolution.cpp", "experimental-map-path"): 1,
    ("compiler/sema/src/pipeline/SemanticsValidatorPassesStructLayouts.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/validator/SemanticsValidatorResultHelpers.cpp", "experimental-map-path"): 1,
    ("compiler/sema/src/validator/SemanticsValidatorResultHelpers.cpp", "map-backing-type-symbol"): 1,
    ("compiler/sema/src/statements/SemanticsValidatorStatement.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/statements/SemanticsValidatorStatement.cpp", "map-backing-type-symbol"): 2,
    ("compiler/sema/src/statements/SemanticsValidatorStatementContainerHelpers.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/statements/SemanticsValidatorStatementPrintability.cpp", "experimental-map-path"): 2,
    ("compiler/sema/src/statements/SemanticsValidatorStatementReturns.cpp", "experimental-map-path"): 1,
    ("compiler/sema/src/statements/SemanticsValidatorStatementReturns.cpp", "map-backing-type-symbol"): 1,
    ("compiler/sema/src/monomorph/TemplateMonomorphBindingCallInference.h", "experimental-map-path"): 6,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h",
        "experimental-map-path",
    ): 2,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h",
        "map-backing-type-symbol",
    ): 2,
    ("compiler/sema/src/monomorph/TemplateMonomorphCoreUtilities.h", "experimental-map-path"): 2,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h",
        "entry-backing-type-symbol",
    ): 1,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h",
        "experimental-map-path",
    ): 4,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h",
        "experimental-map-path",
    ): 4,
    (
        "compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h",
        "map-backing-type-symbol",
    ): 1,
    ("compiler/sema/src/monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h", "experimental-map-path"): 2,
    ("compiler/sema/src/monomorph/rewrites/TemplateMonomorphExpressionRewrite.h", "experimental-map-path"): 4,
    ("compiler/sema/src/monomorph/TemplateMonomorphFallbackTypeInference.h", "experimental-map-path"): 9,
    ("compiler/sema/src/monomorph/TemplateMonomorphFallbackTypeInference.h", "map-backing-type-symbol"): 2,
    ("compiler/sema/src/monomorph/TemplateMonomorphFallbackTypeInference.h", "map-type-text"): 5,
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Check production C++ for PrimeStruct map backing traces. "
            "Current classified experimental_map/Map__ residue is allowed "
            "only up to the checked-in inventory; any new file or count "
            "increase fails. Tests, docs, stdlib .prime files, ordinary C++ "
            "std::map usage, generic mapping names, and source-map "
            "infrastructure are not scanned or matched."
        )
    )
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="repository root",
    )
    return parser.parse_args()


def normalize_path(path: Path) -> str:
    return path.as_posix()


def iter_sources(root: Path) -> list[Path]:
    sources: list[Path] = []
    for scan_root in (root / "compiler", root / "runtime"):
        if not scan_root.exists():
            continue
        for path in scan_root.rglob("*"):
            if path.is_file() and path.suffix in SCANNED_SUFFIXES:
                sources.append(path)
    return sorted(sources)


def collect_counts(root: Path) -> dict[tuple[str, str], int]:
    counts: dict[tuple[str, str], int] = {}
    for path in iter_sources(root):
        rel_path = normalize_path(path.relative_to(root))
        try:
            text = path.read_text(encoding="utf-8")
        except UnicodeDecodeError as exc:
            raise SystemExit(f"Unable to read {rel_path} as UTF-8: {exc}") from exc
        for line in text.splitlines():
            for pattern in TRACE_PATTERNS:
                matches = pattern.regex.findall(line)
                if matches:
                    key = (rel_path, pattern.id)
                    counts[key] = counts.get(key, 0) + len(matches)
    return counts


def collect_violations(
    observed: dict[tuple[str, str], int],
) -> list[tuple[str, str, int, int]]:
    violations: list[tuple[str, str, int, int]] = []
    for (path, pattern_id), count in sorted(observed.items()):
        allowed = ALLOWED_MAX_COUNTS.get((path, pattern_id), 0)
        if count > allowed:
            violations.append((path, pattern_id, count, allowed))
    return violations


def main() -> int:
    args = parse_args()
    root = args.root.resolve()
    observed = collect_counts(root)
    violations = collect_violations(observed)

    if violations:
        print("Map backing trace check failed:", file=sys.stderr)
        for path, pattern_id, count, allowed in violations:
            print(
                f"  - {path}: pattern {pattern_id} has {count} traces "
                f"(allowed {allowed})",
                file=sys.stderr,
            )
        return 1

    observed_total = sum(observed.values())
    allowed_total = sum(ALLOWED_MAX_COUNTS.values())
    print(
        "Map backing trace check passed. "
        f"{observed_total} production traces observed "
        f"within {allowed_total} allowed inventory slots."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
