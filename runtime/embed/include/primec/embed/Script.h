#pragma once

#include <atomic>
#include <bit>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace primec::embed {

// Primitive types that can cross the host boundary.
enum class HostType : uint8_t { Void, I32, I64, U64, F32, F64, Bool, String, U8, Text };

// How a host function takes part in a run that puts tasks on threads (`--vm-threads`, docs/spec/vm-design.md, Tasks
// on threads). `Serialized` (the default): never entered by two threads at once, behind one lock shared with prints
// and file operations, so a call that blocks blocks every task's host calls. `Reentrant`: runs without the lock, may
// be entered by several threads at once and a call that blocks blocks only its own task; the callable must be thread
// safe. `MainThreadOnly`: runs on the thread that started the run (the native UI) and faults with `<name> called off
// the main thread` when a spawned task calls it. A run without threads ignores it.
enum class HostThreading : uint8_t { Serialized, Reentrant, MainThreadOnly };

namespace detail {
template <class T> struct HostTypeOf;
template <> struct HostTypeOf<void> { static constexpr HostType value = HostType::Void; };
template <> struct HostTypeOf<int32_t> { static constexpr HostType value = HostType::I32; };
template <> struct HostTypeOf<int64_t> { static constexpr HostType value = HostType::I64; };
template <> struct HostTypeOf<uint64_t> { static constexpr HostType value = HostType::U64; };
template <> struct HostTypeOf<uint8_t> { static constexpr HostType value = HostType::U8; };
template <> struct HostTypeOf<float> { static constexpr HostType value = HostType::F32; };
template <> struct HostTypeOf<double> { static constexpr HostType value = HostType::F64; };
template <> struct HostTypeOf<bool> { static constexpr HostType value = HostType::Bool; };
// Strings are host function parameters (static `string` text, from a literal), host function results
// (a `String` in the script, copied into the script's string heap) and exported function arguments and
// results (a `String` in the script; results are returned as std::string).
template <> struct HostTypeOf<std::string_view> { static constexpr HostType value = HostType::String; };
template <> struct HostTypeOf<std::string> { static constexpr HostType value = HostType::String; };
template <> struct HostTypeOf<const char *> { static constexpr HostType value = HostType::String; };
}  // namespace detail

// Owned text across the host boundary (a `String` in the script). A host function takes it as a
// `HostTextView` (the bytes, valid during the call) and returns it as a `HostText`, which the VM copies
// into a string-heap block the script owns.
struct HostText {
  std::string value;
  HostText() = default;
  HostText(std::string text) : value(std::move(text)) {}
  HostText(std::string_view text) : value(text) {}
  HostText(const char *text) : value(text == nullptr ? "" : text) {}
};

struct HostTextView {
  std::string_view value;
  HostTextView() = default;
  HostTextView(std::string_view text) : value(text) {}
  operator std::string_view() const { return value; }
};

namespace detail {
template <> struct HostTypeOf<HostText> { static constexpr HostType value = HostType::Text; };
template <> struct HostTypeOf<HostTextView> { static constexpr HostType value = HostType::Text; };

template <class T> inline constexpr bool IsStringLike = HostTypeOf<std::remove_cvref_t<T>>::value == HostType::String;

// Raw VM slot <-> C++ value (i32 is sign-extended, floats are bit patterns).
template <class T> T fromSlot(uint64_t slot) {
  if constexpr (std::is_same_v<T, int32_t>) {
    return static_cast<int32_t>(slot);
  } else if constexpr (std::is_same_v<T, int64_t>) {
    return static_cast<int64_t>(slot);
  } else if constexpr (std::is_same_v<T, uint64_t>) {
    return slot;
  } else if constexpr (std::is_same_v<T, uint8_t>) {
    return static_cast<uint8_t>(slot);
  } else if constexpr (std::is_same_v<T, float>) {
    return std::bit_cast<float>(static_cast<uint32_t>(slot));
  } else if constexpr (std::is_same_v<T, double>) {
    return std::bit_cast<double>(slot);
  } else if constexpr (std::is_same_v<T, HostTextView>) {
    return HostTextView(*reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(slot)));
  } else if constexpr (std::is_same_v<T, std::string_view>) {
    return std::string_view(*reinterpret_cast<const std::string *>(static_cast<uintptr_t>(slot)));
  } else if constexpr (std::is_same_v<T, std::string>) {
    return *reinterpret_cast<const std::string *>(static_cast<uintptr_t>(slot));
  } else {
    return slot != 0;
  }
}

template <class T> uint64_t toSlot(T value) {
  if constexpr (std::is_same_v<T, int32_t>) {
    return static_cast<uint64_t>(static_cast<int64_t>(value));
  } else if constexpr (std::is_same_v<T, int64_t>) {
    return static_cast<uint64_t>(value);
  } else if constexpr (std::is_same_v<T, uint64_t>) {
    return value;
  } else if constexpr (std::is_same_v<T, uint8_t>) {
    return value;
  } else if constexpr (std::is_same_v<T, float>) {
    return std::bit_cast<uint32_t>(value);
  } else if constexpr (std::is_same_v<T, double>) {
    return std::bit_cast<uint64_t>(value);
  } else {
    return value ? 1u : 0u;
  }
}

// Slot for one call argument: strings are copied into `strings` and the slot is
// their index there; everything else uses the normal VM slot encoding.
template <class T> uint64_t callArgumentSlot(const T &value, std::vector<std::string> &strings) {
  if constexpr (IsStringLike<T>) {
    strings.emplace_back(std::string_view(value));
    return strings.size() - 1;
  } else {
    return toSlot<T>(value);
  }
}

template <class F> struct CallableTraits : CallableTraits<decltype(&F::operator())> {};
template <class C, class R, class... A> struct CallableTraits<R (C::*)(A...) const> {
  using Result = R;
  using Args = std::tuple<A...>;
};
template <class C, class R, class... A> struct CallableTraits<R (C::*)(A...)> {
  using Result = R;
  using Args = std::tuple<A...>;
};
template <class R, class... A> struct CallableTraits<R (*)(A...)> {
  using Result = R;
  using Args = std::tuple<A...>;
};
} // namespace detail

// Host functions a script may call, keyed by name. Signatures are deduced from
// the C++ callable (int32_t, int64_t, uint64_t, float, double, bool; void or
// one of those as the result) and must match what the script declares.
class HostBindings {
public:
  using RawInvoke = std::function<bool(const uint64_t *args, uint64_t &result, std::string &error)>;
  // For text-returning host functions: the text is copied into a string-heap block of the script.
  using RawStringInvoke = std::function<bool(const uint64_t *args, std::string &result, std::string &error)>;

  struct Entry {
    std::string name;
    std::vector<HostType> parameters;
    HostType returnType = HostType::Void;
    RawInvoke invoke;
    RawStringInvoke invokeString;
    HostThreading threading = HostThreading::Serialized;
  };

  template <class F> void bind(std::string name, F callable) {
    using Traits = detail::CallableTraits<F>;
    bindTyped(std::move(name), std::move(callable), static_cast<typename Traits::Args *>(nullptr),
              static_cast<typename Traits::Result *>(nullptr));
  }

  void bindRaw(std::string name, std::vector<HostType> parameters, HostType returnType, RawInvoke invoke);
  void bindRawString(std::string name, std::vector<HostType> parameters, RawStringInvoke invoke,
                     HostType returnType = HostType::Text);
  // Sets how the bound function `name` runs under threads; false when nothing is bound under that name. A later
  // `bind` of the same name resets it to the default.
  bool setThreading(const std::string &name, HostThreading threading);
  const std::vector<Entry> &entries() const { return entries_; }

private:
  template <class F, class... A, class R>
  void bindTyped(std::string name, F callable, std::tuple<A...> *, R *) {
    if constexpr (detail::HostTypeOf<R>::value == HostType::String || detail::HostTypeOf<R>::value == HostType::Text) {
      static_assert(std::is_same_v<R, std::string> || std::is_same_v<R, std::string_view> || std::is_same_v<R, HostText>,
                    "text host function results must be std::string, std::string_view or HostText");
      RawStringInvoke invoke = [callable = std::move(callable)](const uint64_t *args, std::string &result,
                                                                std::string &) mutable {
        return callString<A...>(callable, args, result, std::index_sequence_for<A...>{});
      };
      bindRawString(std::move(name), {detail::HostTypeOf<std::remove_cvref_t<A>>::value...}, std::move(invoke),
                    HostType::Text);
    } else {
      RawInvoke invoke = [callable = std::move(callable)](const uint64_t *args, uint64_t &result,
                                                          std::string &) mutable {
        return call<R, A...>(callable, args, result, std::index_sequence_for<A...>{});
      };
      bindRaw(std::move(name), {detail::HostTypeOf<std::remove_cvref_t<A>>::value...}, detail::HostTypeOf<R>::value,
              std::move(invoke));
    }
  }

  template <class... A, class F, size_t... I>
  static bool callString(F &callable, const uint64_t *args, std::string &result, std::index_sequence<I...>) {
    if constexpr (std::is_same_v<decltype(callable(detail::fromSlot<std::remove_cvref_t<A>>(args[I])...)), HostText>) {
      result = std::move(callable(detail::fromSlot<std::remove_cvref_t<A>>(args[I])...).value);
    } else {
      result = std::string(callable(detail::fromSlot<std::remove_cvref_t<A>>(args[I])...));
    }
    return true;
  }

  template <class R, class... A, class F, size_t... I>
  static bool call(F &callable, const uint64_t *args, uint64_t &result, std::index_sequence<I...>) {
    if constexpr (std::is_void_v<R>) {
      callable(detail::fromSlot<std::remove_cvref_t<A>>(args[I])...);
      result = 0;
    } else {
      result = detail::toSlot<R>(callable(detail::fromSlot<std::remove_cvref_t<A>>(args[I])...));
    }
    return true;
  }

  std::vector<Entry> entries_;
};

// Signature of a function a script exports to the host (see
// ScriptEngine::exportFunction / Script::call).
struct ExportSignature {
  std::vector<HostType> parameters;
  HostType returnType = HostType::Void;
};

// Result of `Script::call`. Failures (unknown function, signature mismatch,
// missing host binding, VM error) are data, never exceptions.
template <class R> struct CallResult {
  bool ok = false;
  R value{};
  std::string diagnostics;
};
template <> struct CallResult<void> {
  bool ok = false;
  std::string diagnostics;
};

// Outcome of compiling or running a script. Failures are reported as data:
// the embed API never exits the process or writes to stdout/stderr itself.
struct ScriptResult {
  bool ok = false;
  // Return value of `main` truncated to 32 bits, like the primevm exit code.
  int exitCode = 0;
  // Diagnostic text in the same plain format the CLI prints on failure.
  std::string diagnostics;
};

// Where a run's output goes and how it is stopped (Script::run).
struct RunOptions {
  // Receives the program's stdout (fd 1) and stderr (fd 2) in program order instead of the process streams. The
  // chunk is valid during the call; it runs on the thread that runs the script.
  std::function<void(int fd, std::string_view chunk)> output;
  // When set and it becomes true the run stops with the diagnostic "VM error: execution stopped". A run with a
  // flag uses the plain interpreter, which polls it. The flag must outlive the run.
  const std::atomic<bool> *cancel = nullptr;
  // Runs each task of a script that spawns tasks on an OS thread of its own (`--vm-threads`, docs/spec/vm-design.md,
  // Tasks on threads; see HostThreading for host functions). A fault of any task or the cancel flag stops every
  // thread; `run` returns after all of them are joined, so the process and the next `run` are unaffected. A script
  // without tasks starts no thread and runs as it does without this option.
  bool threads = false;
  // Synchronization record and replay (`--vm-record-sync`, `--vm-replay-sync`; docs/spec/vm-design.md). With
  // `threads`, a non-empty `syncRecord` writes the order of the run's synchronization events to that file; without
  // `threads`, a non-empty `syncReplay` runs the script on the deterministic scheduler in the order that file has,
  // and `run` fails with a diagnostic when the file belongs to another script or the run cannot follow it. Host calls
  // are not recorded: a script that reads from the outside is replayed only if the host answers the same.
  std::string syncRecord;
  std::string syncReplay;
};

// A library a script was linked with (ScriptEngine::addLibrary): the library's name and the hash of its interface at
// the time the script was compiled.
struct LibraryReference {
  std::string name;
  std::string interfaceHash;
};

// A compiled script. Cheap to copy (shares the compiled module); `run` may be
// called repeatedly without recompiling.
class Script {
public:
  Script() = default;

  // False when compilation failed; `diagnostics()` then says why.
  bool valid() const { return module_ != nullptr || exports_ != nullptr; }
  const std::string &diagnostics() const { return diagnostics_; }
  // The source files the compile of the entry read (the script, its imports and the stdlib files it included):
  // absolute, sorted, without duplicates. Empty for a script loaded from bytecode.
  const std::vector<std::string> &sourceFiles() const {
    return sourceFiles_;
  }

  // The libraries whose interface the script imported, sorted by name: the code of each is merged into the compiled
  // module, so the script runs without the archives. `saveBytecode` records them and `loadBytecode` reads them back.
  const std::vector<LibraryReference> &libraries() const {
    return libraries_;
  }

  // Runs the entry definition. `args` become the script's argv after the
  // leading program name.
  ScriptResult run(const std::vector<std::string> &args = {}) const;
  // The same with the output captured and/or the run cancellable.
  ScriptResult run(const std::vector<std::string> &args, const RunOptions &options) const;

  // Calls a function exported with ScriptEngine::exportFunction. Arguments and
  // the result are the primitive types int32_t, int64_t, uint64_t, float,
  // double, and bool; the call's types must match the export's declaration.
  //   engine.exportFunction<double(int32_t, double)>("scale");
  //   auto r = script.call<double>("scale", 3, 2.5);   // r.ok, r.value
  // String arguments (std::string_view, std::string, const char *) are copied
  // into the call, and `call<std::string>` returns a string result.
  template <class R, class... A> CallResult<R> call(std::string_view name, A... args) const;

  // Exports available for `call`, rendered like "scale(i32, f64) -> f64".
  std::vector<std::string> exportedFunctions() const;

  // Registers a host function for this script (replacing any earlier binding of
  // the same name). Every host function the script declares must be bound with
  // a matching signature before `run`; otherwise `run` fails with a diagnostic
  // and executes nothing.
  template <class F> void bind(std::string name, F callable) { hostBindings_.bind(std::move(name), std::move(callable)); }
  // Registers a host function that reads its arguments as raw slots and can fail a run with a message of its own:
  // `invoke` returns false with `error` set and the run stops with "VM error: <error>". Text arguments are read with
  // `detail::fromSlot<HostTextView>`. `bindRawString` is the form for a function that returns text.
  void bindRaw(std::string name,
               std::vector<HostType> parameters,
               HostType returnType,
               HostBindings::RawInvoke invoke) {
    hostBindings_.bindRaw(std::move(name), std::move(parameters), returnType, std::move(invoke));
  }
  void bindRawString(std::string name,
                     std::vector<HostType> parameters,
                     HostBindings::RawStringInvoke invoke) {
    hostBindings_.bindRawString(std::move(name), std::move(parameters), std::move(invoke));
  }
  // Registers how an already bound host function runs when tasks run on threads (HostThreading above); false when
  // `name` is not bound.
  bool setHostThreading(const std::string &name, HostThreading threading) {
    return hostBindings_.setThreading(name, threading);
  }
  const HostBindings &hostBindings() const { return hostBindings_; }
  // Lets this script run foreign (C) functions its module calls (ScriptEngine::allowForeignCode does this for the scripts
  // an engine compiles); a script loaded from bytecode never may unless the host says so here. A script that calls
  // foreign code and is not allowed to is an error of the run.
  void allowForeignCode(std::vector<std::string> linkArgs = {}) {
    foreignCodeAllowed_ = true;
    foreignLinkArgs_ = std::move(linkArgs);
  }

  // Names the host functions this script declares, with their signatures
  // rendered like "host_add(i32, i32) -> i32".
  std::vector<std::string> requiredHostFunctions() const;

  // Checks that every required host function is bound with a matching
  // signature. `run` performs the same check.
  bool checkHostBindings(std::string &error) const;

  // Serializes the compiled module to portable bytecode. Returns false with
  // `error` set when the script is not valid. A script linked with libraries is saved with their names and interface
  // hashes beside the code (`libraries()`). Ship the bytes to a host that
  // links only the runtime-only library (for example iOS, where in-process
  // code generation is unavailable) and load them with `loadBytecode`.
  bool saveBytecode(std::vector<uint8_t> &out, std::string &error) const;

  // Loads bytecode produced by `saveBytecode`. The module is validated for
  // the VM; corrupt, truncated, or incompatible bytes yield an invalid Script
  // whose `diagnostics()` explains why.
  static Script loadBytecode(const std::vector<uint8_t> &bytes, const std::string &name = "script");

  // Implementation details, exposed only so the library's own helpers can name them.
  struct Module;
  struct ExportTable;

private:
  friend class ScriptEngine;
  // `arguments` holds raw slots; a String argument's slot is an index into
  // `strings` (the copied text).
  bool callRaw(std::string_view name,
               const std::vector<HostType> &argumentTypes,
               const std::vector<uint64_t> &arguments,
               const std::vector<std::string> &strings,
               HostType returnType,
               uint64_t &result,
               std::string &stringResult,
               std::string &error) const;

  std::shared_ptr<const Module> module_;
  std::shared_ptr<const ExportTable> exports_;
  std::string name_;
  std::string diagnostics_;
  std::vector<std::string> sourceFiles_;
  std::vector<LibraryReference> libraries_;
  HostBindings hostBindings_;
  // The C++ compile arguments of the foreign bridge (ScriptEngine::allowForeignCode); empty when none is allowed.
  bool foreignCodeAllowed_ = false;
  std::vector<std::string> foreignLinkArgs_;
};

template <class R, class... A> CallResult<R> Script::call(std::string_view name, A... args) const {
  static_assert(!detail::IsStringLike<R> || std::is_same_v<R, std::string>,
                "exported functions return strings as std::string");
  CallResult<R> out;
  std::vector<std::string> strings;
  const std::vector<HostType> types{detail::HostTypeOf<std::remove_cvref_t<A>>::value...};
  const std::vector<uint64_t> slots{detail::callArgumentSlot(args, strings)...};
  uint64_t result = 0;
  std::string stringResult;
  out.ok = callRaw(name, types, slots, strings, detail::HostTypeOf<R>::value, result, stringResult, out.diagnostics);
  if constexpr (std::is_same_v<R, std::string>) {
    if (out.ok) {
      out.value = std::move(stringResult);
    }
  } else if constexpr (!std::is_void_v<R>) {
    if (out.ok) {
      out.value = detail::fromSlot<R>(result);
    }
  }
  return out;
}

} // namespace primec::embed
