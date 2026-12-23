#pragma once

// The part of the libclang C API that primec-bindgen uses, declared here so the tool builds against the libclang shared
// library alone (the clang-c headers ship in the LLVM development packages, not with every toolchain). The C API is
// ABI stable: these layouts and enumerator values are those of clang-c/Index.h and clang-c/CXString.h.

extern "C" {

using CXIndex = void *;
using CXTranslationUnit = void *;

struct CXString {
  const void *data;
  unsigned privateFlags;
};
struct CXCursor {
  int kind;
  int xdata;
  const void *data[3];
};
struct CXType {
  int kind;
  void *data[2];
};
struct CXSourceLocation {
  const void *ptrData[2];
  unsigned intData;
};
struct CXSourceRange {
  const void *ptrData[2];
  unsigned beginIntData;
  unsigned endIntData;
};
struct CXToken {
  unsigned intData[4];
  void *ptrData;
};

enum CXChildVisitResult {
  CXChildVisit_Break = 0,
  CXChildVisit_Continue = 1,
  CXChildVisit_Recurse = 2
};
using CXCursorVisitor = CXChildVisitResult (*)(CXCursor cursor, CXCursor parent, void *clientData);

enum CXCursorKind {
  CXCursor_StructDecl = 2,
  CXCursor_UnionDecl = 3,
  CXCursor_EnumDecl = 5,
  CXCursor_ClassDecl = 4,
  CXCursor_FieldDecl = 6,
  CXCursor_EnumConstantDecl = 7,
  CXCursor_ParmDecl = 10,
  CXCursor_FunctionDecl = 8,
  CXCursor_TypedefDecl = 20,
  CXCursor_CXXMethod = 21,
  CXCursor_Namespace = 22,
  CXCursor_Constructor = 24,
  CXCursor_Destructor = 25,
  CXCursor_TemplateTypeParameter = 27,
  CXCursor_FunctionTemplate = 30,
  CXCursor_MacroDefinition = 501,
};

enum CXTypeKind {
  CXType_Invalid = 0,
  CXType_Void = 2,
  CXType_Bool = 3,
  CXType_Char_U = 4,
  CXType_UChar = 5,
  CXType_UShort = 8,
  CXType_UInt = 9,
  CXType_ULong = 10,
  CXType_ULongLong = 11,
  CXType_Char_S = 13,
  CXType_SChar = 14,
  CXType_Short = 16,
  CXType_Int = 17,
  CXType_Long = 18,
  CXType_LongLong = 19,
  CXType_Float = 21,
  CXType_Double = 22,
  CXType_Pointer = 101,
  CXType_Record = 105,
  CXType_Enum = 106,
  CXType_Typedef = 107,
  CXType_FunctionProto = 111,
  CXType_FunctionNoProto = 110,
  CXType_ConstantArray = 112,
  CXType_Elaborated = 119,
};

enum CXTokenKind {
  CXToken_Punctuation = 0,
  CXToken_Keyword = 1,
  CXToken_Identifier = 2,
  CXToken_Literal = 3
};

constexpr unsigned CXTranslationUnit_DetailedPreprocessingRecord = 0x01;
constexpr unsigned CXTranslationUnit_SkipFunctionBodies = 0x40;

CXIndex clang_createIndex(int excludeDeclarationsFromPCH, int displayDiagnostics);
void clang_disposeIndex(CXIndex index);
CXTranslationUnit clang_parseTranslationUnit(CXIndex index,
                                             const char *sourceFilename,
                                             const char *const *commandLineArgs,
                                             int numCommandLineArgs,
                                             void *unsavedFiles,
                                             unsigned numUnsavedFiles,
                                             unsigned options);
void clang_disposeTranslationUnit(CXTranslationUnit unit);
unsigned clang_getNumDiagnostics(CXTranslationUnit unit);
void *clang_getDiagnostic(CXTranslationUnit unit, unsigned index);
CXString clang_formatDiagnostic(void *diagnostic, unsigned options);
unsigned clang_defaultDiagnosticDisplayOptions(void);
int clang_getDiagnosticSeverity(void *diagnostic);
void clang_disposeDiagnostic(void *diagnostic);
const char *clang_getCString(CXString string);
void clang_disposeString(CXString string);
CXCursor clang_getTranslationUnitCursor(CXTranslationUnit unit);
unsigned clang_visitChildren(CXCursor parent, CXCursorVisitor visitor, void *clientData);
CXCursorKind clang_getCursorKind(CXCursor cursor);
CXString clang_getCursorSpelling(CXCursor cursor);
CXType clang_getCursorType(CXCursor cursor);
CXType clang_getCursorResultType(CXCursor cursor);
int clang_Cursor_getNumArguments(CXCursor cursor);
CXCursor clang_Cursor_getArgument(CXCursor cursor, unsigned index);
unsigned clang_Cursor_isVariadic(CXCursor cursor);
unsigned clang_Cursor_isMacroFunctionLike(CXCursor cursor);
CXSourceLocation clang_getCursorLocation(CXCursor cursor);
CXSourceRange clang_getCursorExtent(CXCursor cursor);
int clang_Location_isFromMainFile(CXSourceLocation location);
CXString clang_getTypeSpelling(CXType type);
CXType clang_getCanonicalType(CXType type);
CXType clang_getPointeeType(CXType type);
CXType clang_getArrayElementType(CXType type);
long long clang_getArraySize(CXType type);
unsigned clang_isConstQualifiedType(CXType type);
CXCursor clang_getTypeDeclaration(CXType type);
long long clang_Type_getSizeOf(CXType type);
long long clang_Type_getAlignOf(CXType type);
unsigned clang_isPODType(CXType type);
long long clang_getEnumConstantDeclValue(CXCursor cursor);
unsigned clang_isCursorDefinition(CXCursor cursor);
unsigned clang_CXXMethod_isConst(CXCursor cursor);
unsigned clang_CXXMethod_isStatic(CXCursor cursor);
unsigned clang_CXXMethod_isDeleted(CXCursor cursor);
unsigned clang_CXXConstructor_isCopyConstructor(CXCursor cursor);
unsigned clang_CXXConstructor_isMoveConstructor(CXCursor cursor);
int clang_getCXXAccessSpecifier(CXCursor cursor);
int clang_getCursorExceptionSpecificationType(CXCursor cursor);
unsigned clang_equalTypes(CXType a, CXType b);
void clang_tokenize(CXTranslationUnit unit,
                    CXSourceRange range,
                    CXToken **tokens,
                    unsigned *numTokens);
void clang_disposeTokens(CXTranslationUnit unit, CXToken *tokens, unsigned numTokens);
CXTokenKind clang_getTokenKind(CXToken token);
CXString clang_getTokenSpelling(CXTranslationUnit unit, CXToken token);
}
