#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "third_party/doctest.h"

#include "primec/pipeline/CompilePipeline.h"
#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrBackends.h"
#include "primec/ir/IrPreparation.h"
#include "primec/backend/IrToGlslEmitter.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaFromPsir.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/frontend/Lexer.h"
#include "primec/backend/NativeEmitter.h"
#include "primec/frontend/Parser.h"
#include "primec/support/ProcessRunner.h"
#include "primec/semantics/Semantics.h"
#include "tests/support/IrLowererTestHelpers.h"

#include "test_ir_pipeline_backends_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.backends.cpp_vm");

#include "test_ir_pipeline_backends_cpp_vm_exec_module.h"
#include "test_ir_pipeline_backends_cpp_vm_indirect_pointer.h"
#include "test_ir_pipeline_backends_cpp_vm_file_read.h"

TEST_SUITE_END();
