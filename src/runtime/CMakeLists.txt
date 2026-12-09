set(PRIMESTRUCT_RUNTIME_SOURCES
  Vm.cpp
  VmNativeJitHost.cpp
  VmHost.cpp
  VmOsHost.cpp
  VmDebugHelpers.cpp
  VmDebugSession.cpp
  VmDebugSessionInstruction.cpp
  VmDebugSessionSetup.cpp
  VmControlFlowOpcodeShared.cpp
  VmExecution.cpp
  VmExecutionKernel.cpp
  VmTaskScheduler.cpp
  VmThreadedTasks.cpp
  VmThreadedSync.cpp
  VmSyncLog.cpp
  VmFastKernel.cpp
  VmFastKernelPrepare.cpp
  VmHeapHelpers.cpp
  VmIoHelpers.cpp
  VmDebugAdapter.cpp
  VmStateSnapshot.cpp
  VmHeapOwners.cpp
  VmDebugDap.cpp
  VmDebugDapProtocol.cpp
  VmTestRunner.cpp
)

add_library(primec_runtime_lib ${PRIMESTRUCT_RUNTIME_SOURCES})
target_include_directories(primec_runtime_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_runtime_lib PUBLIC primec_ir_core_lib primec_support_lib)
primestructEnableWarnings(primec_runtime_lib)


install(TARGETS primec_runtime_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
