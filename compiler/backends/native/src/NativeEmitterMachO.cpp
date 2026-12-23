#include "NativeEmitterInternals.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <Availability.h>
#include <mach/machine.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#endif

namespace primec::native_emitter {

#if defined(__APPLE__)
namespace {

class Sha256 {
public:
  Sha256() {
    reset();
  }

  void reset() {
    state_[0] = 0x6a09e667u;
    state_[1] = 0xbb67ae85u;
    state_[2] = 0x3c6ef372u;
    state_[3] = 0xa54ff53au;
    state_[4] = 0x510e527fu;
    state_[5] = 0x9b05688cu;
    state_[6] = 0x1f83d9abu;
    state_[7] = 0x5be0cd19u;
    totalLen_ = 0;
    bufferLen_ = 0;
  }

  void update(const uint8_t *data, size_t len) {
    if (len == 0) {
      return;
    }
    totalLen_ += len;
    size_t offset = 0;
    if (bufferLen_ > 0) {
      size_t toCopy = std::min(len, sizeof(buffer_) - bufferLen_);
      std::memcpy(buffer_ + bufferLen_, data, toCopy);
      bufferLen_ += toCopy;
      offset += toCopy;
      if (bufferLen_ == sizeof(buffer_)) {
        processBlock(buffer_);
        bufferLen_ = 0;
      }
    }
    while (offset + sizeof(buffer_) <= len) {
      processBlock(data + offset);
      offset += sizeof(buffer_);
    }
    if (offset < len) {
      bufferLen_ = len - offset;
      std::memcpy(buffer_, data + offset, bufferLen_);
    }
  }

  std::array<uint8_t, 32> finalize() {
    uint64_t totalBits = totalLen_ * 8;
    buffer_[bufferLen_++] = 0x80;
    if (bufferLen_ > 56) {
      while (bufferLen_ < 64) {
        buffer_[bufferLen_++] = 0;
      }
      processBlock(buffer_);
      bufferLen_ = 0;
    }
    while (bufferLen_ < 56) {
      buffer_[bufferLen_++] = 0;
    }
    for (int i = 7; i >= 0; --i) {
      buffer_[bufferLen_++] = static_cast<uint8_t>((totalBits >> (i * 8)) & 0xFF);
    }
    processBlock(buffer_);

    std::array<uint8_t, 32> digest{};
    for (size_t i = 0; i < 8; ++i) {
      digest[i * 4 + 0] = static_cast<uint8_t>((state_[i] >> 24) & 0xFF);
      digest[i * 4 + 1] = static_cast<uint8_t>((state_[i] >> 16) & 0xFF);
      digest[i * 4 + 2] = static_cast<uint8_t>((state_[i] >> 8) & 0xFF);
      digest[i * 4 + 3] = static_cast<uint8_t>(state_[i] & 0xFF);
    }
    return digest;
  }

private:
  static uint32_t rotr(uint32_t value, uint32_t bits) {
    return (value >> bits) | (value << (32 - bits));
  }

  void processBlock(const uint8_t *block) {
    static constexpr uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
        0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
        0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
        0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
        0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
        0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
        0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
        0xc67178f2u};

    uint32_t w[64];
    for (size_t i = 0; i < 16; ++i) {
      size_t j = i * 4;
      w[i] = (static_cast<uint32_t>(block[j]) << 24) | (static_cast<uint32_t>(block[j + 1]) << 16) |
             (static_cast<uint32_t>(block[j + 2]) << 8) | static_cast<uint32_t>(block[j + 3]);
    }
    for (size_t i = 16; i < 64; ++i) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state_[0];
    uint32_t b = state_[1];
    uint32_t c = state_[2];
    uint32_t d = state_[3];
    uint32_t e = state_[4];
    uint32_t f = state_[5];
    uint32_t g = state_[6];
    uint32_t h = state_[7];

    for (size_t i = 0; i < 64; ++i) {
      uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t temp1 = h + s1 + ch + k[i] + w[i];
      uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t temp2 = s0 + maj;

      h = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
  }

  uint32_t state_[8]{};
  uint64_t totalLen_ = 0;
  uint8_t buffer_[64]{};
  size_t bufferLen_ = 0;
};

void appendU32BE(std::vector<uint8_t> &out, uint32_t value) {
  out.push_back(static_cast<uint8_t>((value >> 24) & 0xFF));
  out.push_back(static_cast<uint8_t>((value >> 16) & 0xFF));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
  out.push_back(static_cast<uint8_t>(value & 0xFF));
}

void appendU64BE(std::vector<uint8_t> &out, uint64_t value) {
  appendU32BE(out, static_cast<uint32_t>((value >> 32) & 0xFFFFFFFFu));
  appendU32BE(out, static_cast<uint32_t>(value & 0xFFFFFFFFu));
}

bool buildCodeSignature(const std::vector<uint8_t> &image,
                        uint32_t codeLimit,
                        std::vector<uint8_t> &out,
                        std::string &error) {
  constexpr uint32_t superBlobMagic = 0xFADE0CC0u;
  constexpr uint32_t codeDirMagic = 0xFADE0C02u;
  constexpr uint32_t codeDirVersion = 0x20400u;
  constexpr uint32_t codeDirFlags = 0x00000002u; // adhoc
  constexpr uint8_t hashSize = 32;
  constexpr uint8_t hashType = 2; // SHA-256
  constexpr uint8_t platform = 2;
  constexpr uint8_t pageSizeLog2 = 14; // 16KB pages on arm64 macOS

  if (codeLimit == 0 || codeLimit > image.size()) {
    error = "invalid code signature limit";
    return false;
  }

  const std::string identifier = "primec.native";
  const uint32_t headerSize = 88;
  const uint32_t identOffset = headerSize;
  const uint32_t identSize = static_cast<uint32_t>(identifier.size() + 1);
  const uint32_t hashOffset = identOffset + identSize;
  const uint32_t nCodeSlots =
      static_cast<uint32_t>((codeLimit + (1u << pageSizeLog2) - 1) >> pageSizeLog2);
  const uint32_t length = hashOffset + nCodeSlots * hashSize;

  std::vector<uint8_t> codeDir;
  codeDir.reserve(length);
  appendU32BE(codeDir, codeDirMagic);
  appendU32BE(codeDir, length);
  appendU32BE(codeDir, codeDirVersion);
  appendU32BE(codeDir, codeDirFlags);
  appendU32BE(codeDir, hashOffset);
  appendU32BE(codeDir, identOffset);
  appendU32BE(codeDir, 0); // nSpecialSlots
  appendU32BE(codeDir, nCodeSlots);
  appendU32BE(codeDir, codeLimit);
  uint32_t hashInfo = (static_cast<uint32_t>(hashSize) << 24) |
                      (static_cast<uint32_t>(hashType) << 16) |
                      (static_cast<uint32_t>(platform) << 8) | static_cast<uint32_t>(pageSizeLog2);
  appendU32BE(codeDir, hashInfo);
  appendU32BE(codeDir, 0);                 // spare2
  appendU32BE(codeDir, 0);                 // scatterOffset
  appendU32BE(codeDir, 0);                 // teamOffset
  appendU32BE(codeDir, 0);                 // spare3
  appendU64BE(codeDir, 0);                 // codeLimit64
  appendU64BE(codeDir, 0);                 // execSegBase
  appendU64BE(codeDir, 0);                 // execSegLimit
  appendU64BE(codeDir, 0x400000000000ull); // execSegFlags

  codeDir.insert(codeDir.end(), identifier.begin(), identifier.end());
  codeDir.push_back(0);

  const size_t pageSize = static_cast<size_t>(1u << pageSizeLog2);
  for (uint32_t slot = 0; slot < nCodeSlots; ++slot) {
    size_t start = static_cast<size_t>(slot) * pageSize;
    size_t end = std::min(static_cast<size_t>(codeLimit), start + pageSize);
    Sha256 sha;
    // The last page is hashed as far as the code goes (codeLimit), not padded to a full page.
    if (start < end) {
      sha.update(image.data() + start, end - start);
    }
    auto digest = sha.finalize();
    codeDir.insert(codeDir.end(), digest.begin(), digest.end());
  }

  const uint32_t count = 1;
  const uint32_t superSize = 12 + count * 8 + static_cast<uint32_t>(codeDir.size());
  out.clear();
  out.reserve(superSize);
  appendU32BE(out, superBlobMagic);
  appendU32BE(out, superSize);
  appendU32BE(out, count);
  appendU32BE(out, 0); // type: CodeDirectory
  appendU32BE(out, 12 + count * 8);
  out.insert(out.end(), codeDir.begin(), codeDir.end());
  return true;
}

} // namespace

namespace {

// The macOS the image says it was built for (LC_BUILD_VERSION). AppKit picks its look from the SDK a
// program was linked against, and an image with no build version gets the oldest one, so the image
// declares the SDK this build of primec was compiled with, like a program the C++ compiler links.
constexpr uint32_t machOVersion(uint32_t major, uint32_t minor, uint32_t patch) {
  return (major << 16) | (minor << 8) | patch;
}
#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED)
constexpr uint32_t BuildSdkVersion = machOVersion(__MAC_OS_X_VERSION_MAX_ALLOWED / 10000,
                                                  (__MAC_OS_X_VERSION_MAX_ALLOWED / 100) % 100,
                                                  __MAC_OS_X_VERSION_MAX_ALLOWED % 100);
#else
constexpr uint32_t BuildSdkVersion = machOVersion(11, 0, 0);
#endif
constexpr uint32_t MinimumMacOsVersion = machOVersion(11, 0, 0); // the first macOS that runs arm64

bool machOHasData(const MachOData *data) {
  return data != nullptr && data->imports.size() * 8 + data->stateBytes != 0;
}

bool machOHasDwarf(const MachOData *data) {
  return data != nullptr && !data->debugLines.empty();
}

uint32_t dylibCommandSize(const std::string &path) {
  return static_cast<uint32_t>(alignTo(sizeof(dylib_command) + path.size() + 1, 8));
}

uint32_t extraDylibCommandBytes(const MachOData *data) {
  uint32_t bytes = 0;
  if (data != nullptr) {
    for (const std::string &path : data->dylibs) {
      bytes += dylibCommandSize(path);
    }
  }
  return bytes;
}

} // namespace

uint64_t machODataVmAddr(uint32_t codeOffset, uint64_t codeSize) {
  return TextVmAddr + alignTo(static_cast<uint64_t>(codeOffset) + codeSize, PageSize);
}

uint32_t computeMachOCodeOffset(const MachOData *data) {
  const bool withData = machOHasData(data);
  const bool withDwarf = machOHasDwarf(data);
  const std::string dyldPath = "/usr/lib/dyld";
  const std::string libSystemPath = "/usr/lib/libSystem.B.dylib";

  const uint32_t headerSize = sizeof(mach_header_64);
  const uint32_t pageZeroCmdSize = sizeof(segment_command_64);
  const uint32_t dataCmdSize = withData ? sizeof(segment_command_64) + sizeof(section_64) : 0;
  const uint32_t dwarfCmdSize = withDwarf ? sizeof(segment_command_64) + sizeof(section_64) : 0;
  const uint32_t textCmdSize = sizeof(segment_command_64) + sizeof(section_64);
  const uint32_t linkeditCmdSize = sizeof(segment_command_64);
  const uint32_t dylinkerCmdSize =
      static_cast<uint32_t>(alignTo(sizeof(dylinker_command) + dyldPath.size() + 1, 8));
  const uint32_t dylibCmdSize =
      static_cast<uint32_t>(alignTo(sizeof(dylib_command) + libSystemPath.size() + 1, 8));
  const uint32_t dyldInfoCmdSize = sizeof(dyld_info_command);
  const uint32_t symtabCmdSize = sizeof(symtab_command);
  const uint32_t dysymtabCmdSize = sizeof(dysymtab_command);
  const uint32_t funcStartsCmdSize = sizeof(linkedit_data_command);
  const uint32_t dataInCodeCmdSize = sizeof(linkedit_data_command);
  const uint32_t entryCmdSize = sizeof(entry_point_command);
  const uint32_t codeSigCmdSize = sizeof(linkedit_data_command);
  const uint32_t sizeofcmds =
      pageZeroCmdSize + textCmdSize + dataCmdSize + dwarfCmdSize + linkeditCmdSize +
      dylinkerCmdSize + dylibCmdSize + dyldInfoCmdSize + symtabCmdSize + dysymtabCmdSize +
      funcStartsCmdSize + dataInCodeCmdSize + entryCmdSize + codeSigCmdSize +
      sizeof(build_version_command) + sizeof(uuid_command) + extraDylibCommandBytes(data);

  return static_cast<uint32_t>(alignTo(headerSize + sizeofcmds, 16));
}

namespace {

void appendUleb128(std::vector<uint8_t> &out, uint64_t value) {
  do {
    uint8_t byte = static_cast<uint8_t>(value & 0x7Fu);
    value >>= 7;
    if (value != 0) {
      byte |= 0x80u;
    }
    out.push_back(byte);
  } while (value != 0);
}

void appendSleb128(std::vector<uint8_t> &out, int64_t value) {
  bool more = true;
  while (more) {
    uint8_t byte = static_cast<uint8_t>(value & 0x7F);
    value >>= 7;
    const bool signBit = (byte & 0x40) != 0;
    if ((value == 0 && !signBit) || (value == -1 && signBit)) {
      more = false;
    } else {
      byte |= 0x80u;
    }
    out.push_back(byte);
  }
}

void appendU16LE(std::vector<uint8_t> &out, uint16_t value) {
  out.push_back(static_cast<uint8_t>(value & 0xFFu));
  out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
}

void appendU32LE(std::vector<uint8_t> &out, uint32_t value) {
  for (int i = 0; i < 4; ++i) {
    out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xFFu));
  }
}

void appendU64LE(std::vector<uint8_t> &out, uint64_t value) {
  for (int i = 0; i < 8; ++i) {
    out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xFFu));
  }
}

void buildSymtab(const std::vector<MachOSymbol> &symbols,
                 uint64_t textBaseAddr,
                 std::vector<nlist_64> &nlists,
                 std::vector<uint8_t> &strtab,
                 uint32_t &localCount,
                 uint32_t &extCount) {
  nlists.clear();
  strtab.clear();
  localCount = 0;
  extCount = 0;
  if (symbols.empty()) {
    return;
  }
  strtab.push_back(0);
  const auto addSymbol = [&](const MachOSymbol &sym) {
    nlist_64 entry{};
    entry.n_un.n_strx = static_cast<uint32_t>(strtab.size());
    entry.n_type = static_cast<uint8_t>(sym.external ? (N_SECT | N_EXT) : N_SECT);
    entry.n_sect = 1; // __TEXT,__text
    entry.n_desc = 0;
    entry.n_value = textBaseAddr + sym.codeOffset;
    strtab.insert(strtab.end(), sym.name.begin(), sym.name.end());
    strtab.push_back(0);
    nlists.push_back(entry);
  };
  for (const MachOSymbol &sym : symbols) {
    if (!sym.external && !sym.name.empty()) {
      addSymbol(sym);
      ++localCount;
    }
  }
  for (const MachOSymbol &sym : symbols) {
    if (sym.external && !sym.name.empty()) {
      addSymbol(sym);
      ++extCount;
    }
  }
  while (strtab.size() % 8 != 0) {
    strtab.push_back(0);
  }
}

std::vector<uint8_t> buildDwarfDebugLine(const std::vector<MachODebugLineEntry> &rawEntries,
                                         uint64_t textBaseAddr,
                                         uint64_t codeEndOffset) {
  struct Row {
    uint64_t codeOffset = 0;
    uint32_t fileIndex = 1;
    uint32_t line = 1;
  };
  std::vector<std::string> files;
  std::vector<Row> rows;
  rows.reserve(rawEntries.size());
  for (const MachODebugLineEntry &entry : rawEntries) {
    if (entry.line == 0 || entry.file.empty()) {
      continue;
    }
    uint32_t fileIndex = 0;
    for (size_t i = 0; i < files.size(); ++i) {
      if (files[i] == entry.file) {
        fileIndex = static_cast<uint32_t>(i + 1);
        break;
      }
    }
    if (fileIndex == 0) {
      files.push_back(entry.file);
      fileIndex = static_cast<uint32_t>(files.size());
    }
    rows.push_back({entry.codeOffset, fileIndex, entry.line});
  }
  if (rows.empty() || files.empty()) {
    return {};
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
    return a.codeOffset < b.codeOffset;
  });
  std::vector<Row> deduped;
  deduped.reserve(rows.size());
  for (const Row &row : rows) {
    if (!deduped.empty() && deduped.back().codeOffset == row.codeOffset) {
      deduped.back() = row;
      continue;
    }
    if (!deduped.empty() && deduped.back().fileIndex == row.fileIndex &&
        deduped.back().line == row.line) {
      continue;
    }
    deduped.push_back(row);
  }
  std::vector<uint8_t> headerBody;
  headerBody.push_back(4); // minimum_instruction_length (arm64 = 4 bytes)
  headerBody.push_back(1); // maximum_operations_per_instruction (DWARF v4)
  headerBody.push_back(1); // default_is_stmt
  headerBody.push_back(static_cast<uint8_t>(static_cast<int8_t>(-5))); // line_base
  headerBody.push_back(14);                                            // line_range
  headerBody.push_back(13);                                            // opcode_base
  constexpr uint8_t stdOpcodeLengths[12] = {0, 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 1};
  headerBody.insert(headerBody.end(), stdOpcodeLengths, stdOpcodeLengths + 12);
  headerBody.push_back(0); // include_directories terminator
  for (const std::string &file : files) {
    headerBody.insert(headerBody.end(), file.begin(), file.end());
    headerBody.push_back(0);
    appendUleb128(headerBody, 0); // directory_index
    appendUleb128(headerBody, 0); // mtime
    appendUleb128(headerBody, 0); // size
  }
  headerBody.push_back(0); // file_names terminator

  std::vector<uint8_t> program;
  uint64_t curAddr = 0;
  uint32_t curFile = 1;
  uint32_t curLine = 1;
  bool first = true;
  for (const Row &row : deduped) {
    const uint64_t addr = textBaseAddr + row.codeOffset;
    if (first) {
      program.push_back(0); // DW_LNS_extended_op
      appendUleb128(program, 9);
      program.push_back(2); // DW_LNE_set_address
      appendU64LE(program, addr);
      curAddr = addr;
      first = false;
    } else if (addr > curAddr) {
      program.push_back(2); // DW_LNS_advance_pc
      appendUleb128(program, (addr - curAddr) / 4);
      curAddr = addr;
    }
    if (row.fileIndex != curFile) {
      program.push_back(4); // DW_LNS_set_file
      appendUleb128(program, row.fileIndex);
      curFile = row.fileIndex;
    }
    if (row.line != curLine) {
      program.push_back(3); // DW_LNS_advance_line
      appendSleb128(program, static_cast<int64_t>(row.line) - static_cast<int64_t>(curLine));
      curLine = row.line;
    }
    program.push_back(1); // DW_LNS_copy
  }
  const uint64_t endAddr = textBaseAddr + codeEndOffset;
  if (endAddr > curAddr) {
    program.push_back(2); // DW_LNS_advance_pc
    appendUleb128(program, (endAddr - curAddr) / 4);
  }
  program.push_back(0); // DW_LNS_extended_op
  appendUleb128(program, 1);
  program.push_back(1); // DW_LNE_end_sequence

  const uint32_t headerLength = static_cast<uint32_t>(headerBody.size());
  const uint32_t unitLength = static_cast<uint32_t>(2 + 4 + headerBody.size() + program.size());
  std::vector<uint8_t> out;
  out.reserve(4 + unitLength);
  appendU32LE(out, unitLength);
  appendU16LE(out, 4); // DWARF version 4
  appendU32LE(out, headerLength);
  out.insert(out.end(), headerBody.begin(), headerBody.end());
  out.insert(out.end(), program.begin(), program.end());
  return out;
}

// The dyld bind opcodes that fill the pointer slots at the start of segment `segmentIndex` with the
// libSystem functions named by `imports`.
std::vector<uint8_t>
buildBindInfo(const std::vector<std::string> &imports, uint8_t segmentIndex, bool flatLookup) {
  std::vector<uint8_t> bind;
  if (flatLookup) {
    bind.push_back(static_cast<uint8_t>(BIND_OPCODE_SET_DYLIB_SPECIAL_IMM |
                                        (BIND_SPECIAL_DYLIB_FLAT_LOOKUP & 0xF)));
  } else {
    bind.push_back(
        static_cast<uint8_t>(BIND_OPCODE_SET_DYLIB_ORDINAL_IMM | 1)); // libSystem: the first dylib
  }
  for (size_t i = 0; i < imports.size(); ++i) {
    bind.push_back(static_cast<uint8_t>(BIND_OPCODE_SET_SYMBOL_TRAILING_FLAGS_IMM | 0));
    bind.push_back('_');
    bind.insert(bind.end(), imports[i].begin(), imports[i].end());
    bind.push_back(0);
    bind.push_back(static_cast<uint8_t>(BIND_OPCODE_SET_TYPE_IMM | BIND_TYPE_POINTER));
    bind.push_back(static_cast<uint8_t>(BIND_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB | segmentIndex));
    appendUleb128(bind, i * 8);
    bind.push_back(BIND_OPCODE_DO_BIND);
  }
  bind.push_back(BIND_OPCODE_DONE);
  while (bind.size() % 8 != 0) {
    bind.push_back(0);
  }
  return bind;
}

} // namespace

bool buildMachO(const std::vector<uint8_t> &code,
                std::vector<uint8_t> &image,
                std::string &error,
                const MachOData *data) {
  if (code.empty()) {
    error = "native backend requires non-empty code";
    return false;
  }
  const uint64_t dataUsedBytes = data == nullptr ? 0 : data->imports.size() * 8 + data->stateBytes;
  const bool withData = dataUsedBytes != 0;
  const bool withDwarf = machOHasDwarf(data);
  const std::vector<std::string> noDylibs;
  const std::vector<std::string> &extraDylibs = data == nullptr ? noDylibs : data->dylibs;
  const std::vector<uint8_t> bindInfo = withData && !data->imports.empty()
                                            ? buildBindInfo(data->imports, 2, !extraDylibs.empty())
                                            : std::vector<uint8_t>();

  constexpr uint8_t pageSizeLog2 = 14;
  constexpr uint32_t hashSize = 32;
  const std::string identifier = "primec.native";
  const std::string dyldPath = "/usr/lib/dyld";
  const std::string libSystemPath = "/usr/lib/libSystem.B.dylib";

  const uint32_t pageZeroCmdSize = sizeof(segment_command_64);
  const uint32_t textCmdSize = sizeof(segment_command_64) + sizeof(section_64);
  const uint32_t dataCmdSize = withData ? sizeof(segment_command_64) + sizeof(section_64) : 0;
  const uint32_t dwarfCmdSize = withDwarf ? sizeof(segment_command_64) + sizeof(section_64) : 0;
  const uint32_t linkeditCmdSize = sizeof(segment_command_64);
  const uint32_t dylinkerCmdSize =
      static_cast<uint32_t>(alignTo(sizeof(dylinker_command) + dyldPath.size() + 1, 8));
  const uint32_t dylibCmdSize =
      static_cast<uint32_t>(alignTo(sizeof(dylib_command) + libSystemPath.size() + 1, 8));
  const uint32_t dyldInfoCmdSize = sizeof(dyld_info_command);
  const uint32_t symtabCmdSize = sizeof(symtab_command);
  const uint32_t dysymtabCmdSize = sizeof(dysymtab_command);
  const uint32_t funcStartsCmdSize = sizeof(linkedit_data_command);
  const uint32_t dataInCodeCmdSize = sizeof(linkedit_data_command);
  const uint32_t entryCmdSize = sizeof(entry_point_command);
  const uint32_t codeSigCmdSize = sizeof(linkedit_data_command);
  const uint32_t sizeofcmds =
      pageZeroCmdSize + textCmdSize + dataCmdSize + dwarfCmdSize + linkeditCmdSize +
      dylinkerCmdSize + dylibCmdSize + dyldInfoCmdSize + symtabCmdSize + dysymtabCmdSize +
      funcStartsCmdSize + dataInCodeCmdSize + entryCmdSize + codeSigCmdSize +
      sizeof(build_version_command) + sizeof(uuid_command) + extraDylibCommandBytes(data);

  const uint32_t codeOffset = computeMachOCodeOffset(data);
  const uint64_t codeSize = code.size();
  const uint64_t textFileSize = codeOffset + codeSize;
  const uint64_t textVmSize = alignTo(textFileSize, PageSize);
  const uint64_t textBaseAddr = TextVmAddr + codeOffset;

  std::vector<uint8_t> debugLine;
  if (withDwarf) {
    const uint64_t endOffset =
        data->codeEndOffset > 0 ? data->codeEndOffset : static_cast<uint64_t>(code.size());
    debugLine = buildDwarfDebugLine(data->debugLines, textBaseAddr, endOffset);
  }
  const bool emitDwarfSegment = !debugLine.empty();

  std::vector<nlist_64> nlists;
  std::vector<uint8_t> strtab;
  uint32_t localSymCount = 0;
  uint32_t extSymCount = 0;
  if (data != nullptr && !data->symbols.empty()) {
    buildSymtab(data->symbols, textBaseAddr, nlists, strtab, localSymCount, extSymCount);
  }

  // The data segment (when there is one) follows the text pages; __DWARF (when present) follows
  // it; LINKEDIT holds bind opcodes, symbol table, string table, and the code signature.
  const uint64_t dataFileOff = alignTo(textFileSize, PageSize);
  const uint64_t dataVmAddr = TextVmAddr + textVmSize;
  const uint64_t dataSegmentSize = withData ? alignTo(dataUsedBytes, PageSize) : 0;
  const uint64_t dwarfFileOff = dataFileOff + dataSegmentSize;
  const uint64_t dwarfVmAddr = alignTo(dataVmAddr + dataSegmentSize, PageSize);
  const uint64_t dwarfSegmentSize = emitDwarfSegment ? alignTo(debugLine.size(), PageSize) : 0;
  const uint64_t linkeditFileOff = dwarfFileOff + dwarfSegmentSize;
  const uint64_t bindOffset = linkeditFileOff;
  const uint64_t symOffset = alignTo(bindOffset + bindInfo.size(), 8);
  const uint64_t symBytes = static_cast<uint64_t>(nlists.size()) * sizeof(nlist_64);
  const uint64_t strOffset = symOffset + symBytes;
  const uint64_t sigOffset = alignTo(strOffset + strtab.size(), 16);
  const uint32_t codeLimit = static_cast<uint32_t>(sigOffset);

  const uint32_t codeDirHeaderSize = 88;
  const uint32_t identSize = static_cast<uint32_t>(identifier.size() + 1);
  const uint32_t hashOffset = codeDirHeaderSize + identSize;
  const uint32_t nCodeSlots =
      static_cast<uint32_t>((codeLimit + (1u << pageSizeLog2) - 1) >> pageSizeLog2);
  const uint32_t codeDirLength = hashOffset + nCodeSlots * hashSize;
  const uint32_t sigSize = 12 + 8 + codeDirLength;

  const uint64_t linkeditVmAddr = alignTo(dwarfVmAddr + dwarfSegmentSize, PageSize);
  const uint64_t linkeditFileSize = (sigOffset - linkeditFileOff) + sigSize;
  const uint64_t linkeditVmSize = alignTo(linkeditFileSize, PageSize);
  const uint64_t fileSize = sigOffset + sigSize;

  image.assign(static_cast<size_t>(fileSize), 0);

  mach_header_64 header{};
  header.magic = MH_MAGIC_64;
  header.cputype = CPU_TYPE_ARM64;
  header.cpusubtype = CPU_SUBTYPE_ARM64_ALL;
  header.filetype = MH_EXECUTE;
  header.ncmds =
      (withData ? 15 : 14) + (withDwarf ? 1 : 0) + static_cast<uint32_t>(extraDylibs.size());
  header.sizeofcmds = sizeofcmds;
  header.flags = MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_PIE;

  segment_command_64 pageZero{};
  pageZero.cmd = LC_SEGMENT_64;
  pageZero.cmdsize = pageZeroCmdSize;
  std::memcpy(pageZero.segname, "__PAGEZERO", sizeof("__PAGEZERO") - 1);
  pageZero.vmaddr = 0;
  pageZero.vmsize = PageZeroSize;
  pageZero.fileoff = 0;
  pageZero.filesize = 0;
  pageZero.maxprot = 0;
  pageZero.initprot = 0;
  pageZero.nsects = 0;
  pageZero.flags = 0;

  segment_command_64 text{};
  text.cmd = LC_SEGMENT_64;
  text.cmdsize = textCmdSize;
  std::memcpy(text.segname, "__TEXT", sizeof("__TEXT") - 1);
  text.vmaddr = TextVmAddr;
  text.vmsize = textVmSize;
  text.fileoff = 0;
  text.filesize = textFileSize;
  text.maxprot = VM_PROT_READ | VM_PROT_EXECUTE;
  text.initprot = VM_PROT_READ | VM_PROT_EXECUTE;
  text.nsects = 1;
  text.flags = 0;

  section_64 textSection{};
  std::memcpy(textSection.sectname, "__text", sizeof("__text") - 1);
  std::memcpy(textSection.segname, "__TEXT", sizeof("__TEXT") - 1);
  textSection.addr = TextVmAddr + codeOffset;
  textSection.size = codeSize;
  textSection.offset = codeOffset;
  textSection.align = 2;
  textSection.reloff = 0;
  textSection.nreloc = 0;
  textSection.flags = S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS;
  textSection.reserved1 = 0;
  textSection.reserved2 = 0;
  textSection.reserved3 = 0;

  segment_command_64 linkedit{};
  linkedit.cmd = LC_SEGMENT_64;
  linkedit.cmdsize = linkeditCmdSize;
  std::memcpy(linkedit.segname, "__LINKEDIT", sizeof("__LINKEDIT") - 1);
  linkedit.vmaddr = linkeditVmAddr;
  linkedit.vmsize = linkeditVmSize;
  linkedit.fileoff = linkeditFileOff;
  linkedit.filesize = linkeditFileSize;
  linkedit.maxprot = VM_PROT_READ;
  linkedit.initprot = VM_PROT_READ;
  linkedit.nsects = 0;
  linkedit.flags = 0;

  linkedit_data_command codeSig{};
  codeSig.cmd = LC_CODE_SIGNATURE;
  codeSig.cmdsize = codeSigCmdSize;
  codeSig.dataoff = static_cast<uint32_t>(sigOffset);
  codeSig.datasize = sigSize;

  segment_command_64 dataSegment{};
  section_64 dataSection{};
  if (withData) {
    dataSegment.cmd = LC_SEGMENT_64;
    dataSegment.cmdsize = dataCmdSize;
    std::memcpy(dataSegment.segname, "__DATA", sizeof("__DATA") - 1);
    dataSegment.vmaddr = dataVmAddr;
    dataSegment.vmsize = dataSegmentSize;
    dataSegment.fileoff = dataFileOff;
    dataSegment.filesize = dataSegmentSize;
    dataSegment.maxprot = VM_PROT_READ | VM_PROT_WRITE;
    dataSegment.initprot = VM_PROT_READ | VM_PROT_WRITE;
    dataSegment.nsects = 1;
    std::memcpy(dataSection.sectname, "__data", sizeof("__data") - 1);
    std::memcpy(dataSection.segname, "__DATA", sizeof("__DATA") - 1);
    dataSection.addr = dataVmAddr;
    dataSection.size = dataUsedBytes;
    dataSection.offset = static_cast<uint32_t>(dataFileOff);
    dataSection.align = 3;
    dataSection.flags = S_REGULAR;
  }

  segment_command_64 dwarfSegment{};
  section_64 dwarfLineSection{};
  if (withDwarf) {
    dwarfSegment.cmd = LC_SEGMENT_64;
    dwarfSegment.cmdsize = dwarfCmdSize;
    std::memcpy(dwarfSegment.segname, "__DWARF", sizeof("__DWARF") - 1);
    dwarfSegment.vmaddr = dwarfVmAddr;
    dwarfSegment.vmsize = dwarfSegmentSize;
    dwarfSegment.fileoff = dwarfFileOff;
    dwarfSegment.filesize = dwarfSegmentSize;
    dwarfSegment.maxprot = VM_PROT_READ;
    dwarfSegment.initprot = VM_PROT_READ;
    dwarfSegment.nsects = 1;
    std::memcpy(dwarfLineSection.sectname, "__debug_line", sizeof("__debug_line") - 1);
    std::memcpy(dwarfLineSection.segname, "__DWARF", sizeof("__DWARF") - 1);
    dwarfLineSection.addr = dwarfVmAddr;
    dwarfLineSection.size = debugLine.size();
    dwarfLineSection.offset = static_cast<uint32_t>(dwarfFileOff);
    dwarfLineSection.align = 0;
    dwarfLineSection.flags = S_ATTR_DEBUG;
  }

  dyld_info_command dyldInfo{};
  dyldInfo.cmd = LC_DYLD_INFO_ONLY;
  dyldInfo.cmdsize = dyldInfoCmdSize;
  if (!bindInfo.empty()) {
    dyldInfo.bind_off = static_cast<uint32_t>(bindOffset);
    dyldInfo.bind_size = static_cast<uint32_t>(bindInfo.size());
  }

  symtab_command symtab{};
  symtab.cmd = LC_SYMTAB;
  symtab.cmdsize = symtabCmdSize;
  if (!nlists.empty()) {
    symtab.symoff = static_cast<uint32_t>(symOffset);
    symtab.nsyms = static_cast<uint32_t>(nlists.size());
    symtab.stroff = static_cast<uint32_t>(strOffset);
    symtab.strsize = static_cast<uint32_t>(strtab.size());
  }

  dysymtab_command dysymtab{};
  dysymtab.cmd = LC_DYSYMTAB;
  dysymtab.cmdsize = dysymtabCmdSize;
  dysymtab.ilocalsym = 0;
  dysymtab.nlocalsym = localSymCount;
  dysymtab.iextdefsym = localSymCount;
  dysymtab.nextdefsym = extSymCount;
  dysymtab.iundefsym = static_cast<uint32_t>(nlists.size());
  dysymtab.nundefsym = 0;

  linkedit_data_command funcStarts{};
  funcStarts.cmd = LC_FUNCTION_STARTS;
  funcStarts.cmdsize = funcStartsCmdSize;

  linkedit_data_command dataInCode{};
  dataInCode.cmd = LC_DATA_IN_CODE;
  dataInCode.cmdsize = dataInCodeCmdSize;

  size_t offset = 0;
  std::memcpy(image.data() + offset, &header, sizeof(header));
  offset += sizeof(header);
  std::memcpy(image.data() + offset, &pageZero, sizeof(pageZero));
  offset += sizeof(pageZero);
  std::memcpy(image.data() + offset, &text, sizeof(text));
  offset += sizeof(text);
  std::memcpy(image.data() + offset, &textSection, sizeof(textSection));
  offset += sizeof(textSection);
  if (withData) {
    std::memcpy(image.data() + offset, &dataSegment, sizeof(dataSegment));
    offset += sizeof(dataSegment);
    std::memcpy(image.data() + offset, &dataSection, sizeof(dataSection));
    offset += sizeof(dataSection);
  }
  if (withDwarf) {
    std::memcpy(image.data() + offset, &dwarfSegment, sizeof(dwarfSegment));
    offset += sizeof(dwarfSegment);
    std::memcpy(image.data() + offset, &dwarfLineSection, sizeof(dwarfLineSection));
    offset += sizeof(dwarfLineSection);
  }
  std::memcpy(image.data() + offset, &linkedit, sizeof(linkedit));
  offset += sizeof(linkedit);
  dylinker_command dyldCmd{};
  dyldCmd.cmd = LC_LOAD_DYLINKER;
  dyldCmd.cmdsize = dylinkerCmdSize;
  dyldCmd.name.offset = sizeof(dylinker_command);
  std::vector<uint8_t> dyldBlob(dylinkerCmdSize, 0);
  std::memcpy(dyldBlob.data(), &dyldCmd, sizeof(dyldCmd));
  std::memcpy(dyldBlob.data() + dyldCmd.name.offset, dyldPath.c_str(), dyldPath.size() + 1);
  std::memcpy(image.data() + offset, dyldBlob.data(), dyldBlob.size());
  offset += dyldBlob.size();
  dylib_command libSystemCmd{};
  libSystemCmd.cmd = LC_LOAD_DYLIB;
  libSystemCmd.cmdsize = dylibCmdSize;
  libSystemCmd.dylib.name.offset = sizeof(dylib_command);
  libSystemCmd.dylib.timestamp = 2;
  libSystemCmd.dylib.current_version = 0x00010000;
  libSystemCmd.dylib.compatibility_version = 0x00010000;
  std::vector<uint8_t> dylibBlob(dylibCmdSize, 0);
  std::memcpy(dylibBlob.data(), &libSystemCmd, sizeof(libSystemCmd));
  std::memcpy(dylibBlob.data() + libSystemCmd.dylib.name.offset,
              libSystemPath.c_str(),
              libSystemPath.size() + 1);
  std::memcpy(image.data() + offset, dylibBlob.data(), dylibBlob.size());
  offset += dylibBlob.size();
  for (const std::string &path : extraDylibs) {
    dylib_command extraCmd{};
    extraCmd.cmd = LC_LOAD_DYLIB;
    extraCmd.cmdsize = dylibCommandSize(path);
    extraCmd.dylib.name.offset = sizeof(dylib_command);
    extraCmd.dylib.timestamp = 2;
    extraCmd.dylib.current_version = 0x00010000;
    extraCmd.dylib.compatibility_version = 0x00010000;
    std::vector<uint8_t> extraBlob(extraCmd.cmdsize, 0);
    std::memcpy(extraBlob.data(), &extraCmd, sizeof(extraCmd));
    std::memcpy(extraBlob.data() + extraCmd.dylib.name.offset, path.c_str(), path.size() + 1);
    std::memcpy(image.data() + offset, extraBlob.data(), extraBlob.size());
    offset += extraBlob.size();
  }
  std::memcpy(image.data() + offset, &dyldInfo, sizeof(dyldInfo));
  offset += sizeof(dyldInfo);
  std::memcpy(image.data() + offset, &symtab, sizeof(symtab));
  offset += sizeof(symtab);
  std::memcpy(image.data() + offset, &dysymtab, sizeof(dysymtab));
  offset += sizeof(dysymtab);
  std::memcpy(image.data() + offset, &funcStarts, sizeof(funcStarts));
  offset += sizeof(funcStarts);
  std::memcpy(image.data() + offset, &dataInCode, sizeof(dataInCode));
  offset += sizeof(dataInCode);
  entry_point_command entryCmd{};
  entryCmd.cmd = LC_MAIN;
  entryCmd.cmdsize = entryCmdSize;
  entryCmd.entryoff = codeOffset;
  entryCmd.stacksize = 0;
  std::memcpy(image.data() + offset, &entryCmd, sizeof(entryCmd));
  offset += sizeof(entryCmd);
  build_version_command buildVersion{};
  buildVersion.cmd = LC_BUILD_VERSION;
  buildVersion.cmdsize = sizeof(build_version_command);
  buildVersion.platform = PLATFORM_MACOS;
  buildVersion.minos = MinimumMacOsVersion;
  buildVersion.sdk = BuildSdkVersion;
  buildVersion.ntools = 0;
  std::memcpy(image.data() + offset, &buildVersion, sizeof(buildVersion));
  offset += sizeof(buildVersion);
  // dyld wants a UUID once there is a build version: the first bytes of a hash of the code, so the same
  // program always gets the same image.
  uuid_command uuid{};
  uuid.cmd = LC_UUID;
  uuid.cmdsize = sizeof(uuid_command);
  {
    Sha256 sha;
    sha.update(code.data(), code.size());
    const std::array<uint8_t, 32> digest = sha.finalize();
    std::memcpy(uuid.uuid, digest.data(), sizeof(uuid.uuid));
  }
  std::memcpy(image.data() + offset, &uuid, sizeof(uuid));
  offset += sizeof(uuid);
  std::memcpy(image.data() + offset, &codeSig, sizeof(codeSig));

  std::memcpy(image.data() + codeOffset, code.data(), code.size());
  if (!debugLine.empty()) {
    std::memcpy(image.data() + dwarfFileOff, debugLine.data(), debugLine.size());
  }
  if (!bindInfo.empty()) {
    std::memcpy(image.data() + bindOffset, bindInfo.data(), bindInfo.size());
  }
  if (!nlists.empty()) {
    std::memcpy(image.data() + symOffset, nlists.data(), symBytes);
    std::memcpy(image.data() + strOffset, strtab.data(), strtab.size());
  }
  std::vector<uint8_t> signature;
  if (!buildCodeSignature(image, codeLimit, signature, error)) {
    return false;
  }
  if (signature.size() != sigSize) {
    error = "code signature size mismatch";
    return false;
  }
  std::memcpy(image.data() + sigOffset, signature.data(), signature.size());
  return true;
}
#endif

} // namespace primec::native_emitter
