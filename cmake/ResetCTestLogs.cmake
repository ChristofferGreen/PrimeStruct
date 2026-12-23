# Removes the logs a previous ctest run left in <build dir>/Testing/Temporary (run with
#   cmake -DBUILD_DIR=<dir> -P cmake/ResetCTestLogs.cmake).
#
# ctest writes LastTestsFailed.log only when a run ends normally, so a run that is stopped (a signal, a full disk)
# leaves the previous run's file behind, and scripts/compile.sh copies its entries into docs/roadmap/failing_tests.md as the
# failures of the run that just stopped. Deleting the logs at every build makes such a run report "no failure entries
# were found" instead (TODO-6380). The cost: `ctest --rerun-failed` after a rebuild has no list to rerun.
file(GLOB staleLogs "${BUILD_DIR}/Testing/Temporary/LastTest*.log*" "${BUILD_DIR}/Testing/Temporary/CTestCheckpoint.txt")
if(staleLogs)
  file(REMOVE ${staleLogs})
endif()
