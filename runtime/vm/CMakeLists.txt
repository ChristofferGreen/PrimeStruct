primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_RUNTIME_SOURCES
  src/Vm.cpp
  src/VmNativeJitHost.cpp
  src/VmForeignBridge.cpp
  src/VmForeignCall.cpp
  src/VmHost.cpp
  src/VmOsHost.cpp
  src/VmDebugHelpers.cpp
  src/VmDebugSession.cpp
  src/VmDebugSessionInstruction.cpp
  src/VmDebugSessionSetup.cpp
  src/VmControlFlowOpcodeShared.cpp
  src/VmExecution.cpp
  src/VmExecutionKernel.cpp
  src/VmTaskScheduler.cpp
  src/VmThreadedTasks.cpp
  src/VmThreadedSync.cpp
  src/VmSyncLog.cpp
  src/VmFastKernel.cpp
  src/VmFastKernelFromSsa.cpp
  src/VmFastKernelPrepare.cpp
  src/VmFastKernelSimd.cpp
  src/VmKernelBoundary.cpp
  src/VmHeapHelpers.cpp
  src/VmIoHelpers.cpp
  src/VmDebugAdapter.cpp
  src/VmStateSnapshot.cpp
  src/VmHeapOwners.cpp
  src/VmDebugDap.cpp
  src/VmDebugDapProtocol.cpp
  src/VmTestRunner.cpp
)

add_library(primec_runtime_lib ${PRIMESTRUCT_RUNTIME_SOURCES})
target_include_directories(primec_runtime_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_runtime_lib PUBLIC primec_ir_core_lib primec_support_lib)
primestructEnableWarnings(primec_runtime_lib)


install(TARGETS primec_runtime_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
