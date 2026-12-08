#pragma once

#include "primec/runtime/VmHost.h"

namespace primec {

// The file and environment host functions of /std/os (stdlib/std/os/os.prime) for a VM run: ps_os_env_or,
// ps_os_file_size, ps_os_read_file, ps_os_write_file_atomic, ps_os_make_directories and ps_os_remove_file, with the
// results the POSIX shim gives a native build (stdlib/std/os/os_posix.cpp). `primevm` and `primec --emit=vm` bind
// them; an embedding host binds them only when it hands its scripts the file system.
VmHostFunctions vmOsHostFunctions();

} // namespace primec
