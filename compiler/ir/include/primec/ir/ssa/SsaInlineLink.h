#pragma once

#include <string>

#include "primec/ir/Ir.h"
#include "primec/ir/IrLinker.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Applies the conservative leaf-inlining pass of `--inline-ir-calls` directly on
// an `SsaModule` (matching `inlineIrModuleCalls` semantics on PSIR).
// Inlines single-block leaf callees that have no calls, no control flow, and
// end in `Ret` or `RetVoid`; shifts local indices without overflow; handles
// `Call` vs `CallVoid`, synthesizes `PushI32 0` when a `RetVoid` callee is
// called with `Call`, and preserves `debugId`.
// The result is not verified here; callers should run `verifySsaModule`.
bool inlineSsaModuleCalls(SsaModule &module, std::string &error);

// Merges `library` into `module`, preserving `module.entryIndex`.
// Matches `linkIrModule` semantics: function resolution by name, duplicate
// definition rejection, shared-root and identical-instantiation deduplication,
// struct-layout merging and validation, host/foreign-import merging and
// relocation, string-table relocation (honoring `stringPushesMarked`),
// debug-id shifting, and transactional rollback (`module` is unchanged when the
// link fails).
// The result is not verified here; callers should run `verifySsaModule`.
bool linkSsaModule(SsaModule &module,
                   const SsaModule &library,
                   std::string &error,
                   const IrLinkOptions *options = nullptr);

// Converts a legacy PSIR library module (e.g. a `.psir` archive input) to
// `SsaModule` and links it into `module` via `linkSsaModule`.
// `module` is unchanged when conversion or linking fails.
bool linkSsaModuleFromIr(SsaModule &module,
                         const IrModule &libraryIr,
                         std::string &error,
                         const IrLinkOptions *options = nullptr);

// Fails with `undefined symbol <name> (library <library>)` for the first
// function in `module` that is still an import.
bool checkSsaImportsResolved(const SsaModule &module, std::string &error);

} // namespace primec
