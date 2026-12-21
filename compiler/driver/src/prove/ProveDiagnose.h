#pragma once

// The diagnosis of an obligation `primec --prove` could not prove (docs/spec/integration-and-tooling.md, Proofs, and
// docs/architecture/FormalVerificationPlan.md, sections 4.1 and 5.2). A `sat` answer is read back as a model and replayed
// on the VM; an `unknown` answer is read as an exhausted step budget. The result is one of four classes:
//   counterexample_confirmed        the inputs of the model make the function fail on the VM (`vm_verified: true`), or
//                                   the model is an entry state the VM cannot check (`vm_verified: false`)
//   invariant_too_weak              the model rests on a state a loop cut point set free, and the VM found no failure
//   callee_contract_insufficient    the model rests on the result of a callee that its `ensure` leaves free
//   solver_timeout                  the solver answered `unknown`

#include "ProveSolver.h"

#include "primec/ast/Ast.h"
#include "primec/backend/IrBackends.h"
#include "primec/pipeline/ProveVc.h"
#include "primec/support/Options.h"

#include <string>
#include <vector>

namespace primec::prove {

struct DiagnoseRequest {
  const Options *options = nullptr;
  // Null when the VM backend is not available: nothing is replayed.
  const IrBackend *vmBackend = nullptr;
  const Program *program = nullptr;
  const ProveScript *script = nullptr;
  const ProveObligation *obligation = nullptr;
  const SolverInfo *solver = nullptr;
  // What the solver answered to the check: `sat` or `unknown`.
  std::string answer;
};

struct Diagnosis {
  std::string diagnosisClass;
  // One line for the `message` of the diagnostic.
  std::string message;
  // The JSON object of the `proof` member.
  std::string proofJson;
  std::vector<std::string> notes;
};

// False when the solver could not be asked again or gave no model; `Diagnosis` is then left alone.
bool diagnoseObligation(const DiagnoseRequest &request, Diagnosis &out);

} // namespace primec::prove
