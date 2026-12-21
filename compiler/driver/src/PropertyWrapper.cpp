#include "PropertyWrapper.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>

namespace primec::property {

namespace {

constexpr int64_t SentinelBase = 6870000000000000000ll;

struct TypeText {
  std::string name;
  std::vector<std::string> arguments;
};

std::string trim(const std::string &text) {
  size_t start = 0;
  size_t end = text.size();
  while (start < end && std::isspace(static_cast<unsigned char>(text[start]))) {
    ++start;
  }
  while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
    --end;
  }
  return text.substr(start, end - start);
}

// Splits `a, b<c, d>` at the commas outside angle brackets and parentheses.
std::vector<std::string> splitTopLevel(const std::string &text) {
  std::vector<std::string> parts;
  int depth = 0;
  std::string current;
  for (const char ch : text) {
    if (ch == '<' || ch == '(') {
      ++depth;
    } else if (ch == '>' || ch == ')') {
      --depth;
    }
    if (ch == ',' && depth == 0) {
      parts.push_back(trim(current));
      current.clear();
    } else {
      current += ch;
    }
  }
  if (!trim(current).empty()) {
    parts.push_back(trim(current));
  }
  return parts;
}

TypeText parseTypeText(const std::string &raw) {
  const std::string text = trim(raw);
  TypeText type;
  const size_t open = text.find('<');
  if (open == std::string::npos || text.back() != '>') {
    type.name = text;
    return type;
  }
  type.name = trim(text.substr(0, open));
  type.arguments = splitTopLevel(text.substr(open + 1, text.size() - open - 2));
  return type;
}

std::string stripLeadingSlash(const std::string &text) {
  return !text.empty() && text.front() == '/' ? text.substr(1) : text;
}

bool isModifier(const std::string &name) {
  return name == "mut" || name == "copy" || name == "move" || name == "public" ||
         name == "private" || name == "static";
}

// The type a binding spells: its first transform that is not a modifier.
bool bindingType(const Expr &binding, TypeText &out) {
  for (const Transform &transform : binding.transforms()) {
    if (isModifier(transform.name)) {
      continue;
    }
    out.name = transform.name;
    out.arguments = transform.templateArgs;
    return true;
  }
  return false;
}

std::string typeSpelling(const TypeText &type) {
  if (type.arguments.empty()) {
    return type.name;
  }
  std::string text = type.name + "<";
  for (size_t i = 0; i < type.arguments.size(); ++i) {
    text += (i == 0 ? "" : ", ") + type.arguments[i];
  }
  return text + ">";
}

const Definition *findDefinition(const Program &program,
                                 const std::string &name,
                                 const std::string &namespacePrefix) {
  auto find = [&](const std::string &path) -> const Definition * {
    for (const Definition &definition : program.definitions) {
      if (definition.fullPath == path) {
        return &definition;
      }
    }
    return nullptr;
  };
  if (!name.empty() && name.front() == '/') {
    return find(name);
  }
  std::string prefix = namespacePrefix;
  while (true) {
    if (const Definition *found = find(prefix + "/" + name)) {
      return found;
    }
    if (prefix.empty()) {
      return nullptr;
    }
    const size_t slash = prefix.rfind('/');
    prefix = slash == std::string::npos ? std::string() : prefix.substr(0, slash);
  }
}

bool hasTransform(const Expr &binding, const char *name) {
  return std::any_of(binding.transforms().begin(),
                     binding.transforms().end(),
                     [&](const Transform &transform) { return transform.name == name; });
}

bool integerRange(const std::string &name, int64_t &minimum, int64_t &maximum) {
  struct Range {
    const char *name;
    int64_t minimum;
    int64_t maximum;
  };
  static const Range ranges[] = {
      {"i8", -128, 127},
      {"i16", -32768, 32767},
      {"i32", std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()},
      {"int", std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()},
      {"i64", std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max()},
      {"u8", 0, 255},
      {"u16", 0, 65535},
      {"u32", 0, std::numeric_limits<uint32_t>::max()},
      // A slot is an i64, so a generated u64 stops at the largest i64.
      {"u64", 0, std::numeric_limits<int64_t>::max()},
  };
  for (const Range &range : ranges) {
    if (name == range.name) {
      minimum = range.minimum;
      maximum = range.maximum;
      return true;
    }
  }
  return false;
}

// The entries of an enum definition: the `static` bindings of its own type (after semantics an enum is a struct whose
// entries are such bindings; before, they are plain entries).
bool enumEntries(const Definition &definition, std::vector<std::string> &entries) {
  const bool declared = std::any_of(definition.transforms.begin(),
                                    definition.transforms.end(),
                                    [](const Transform &t) { return t.name == "enum"; });
  for (const Expr &statement : definition.statements) {
    if (!statement.isBinding) {
      continue;
    }
    TypeText type;
    if (declared || (hasTransform(statement, "static") && bindingType(statement, type) &&
                     stripLeadingSlash(type.name) == stripLeadingSlash(definition.fullPath))) {
      entries.push_back(statement.name());
    }
  }
  return declared || !entries.empty();
}

bool resolveType(const Program &program,
                 const TypeText &text,
                 const std::string &namespacePrefix,
                 bool inSequence,
                 bool topLevel,
                 PropertyType &out,
                 std::string &error) {
  out = PropertyType();
  out.spelling = typeSpelling(text);
  int64_t minimum = 0;
  int64_t maximum = 0;
  if (text.arguments.empty() && integerRange(text.name, minimum, maximum)) {
    out.kind = TypeKind::Integer;
    out.minimum = minimum;
    out.maximum = maximum;
    if (out.spelling == "int") {
      out.spelling = "i32";
    }
    return true;
  }
  if (text.arguments.empty() && text.name == "bool") {
    out.kind = TypeKind::Bool;
    return true;
  }
  if ((text.name == "vector" || text.name == "array") && text.arguments.size() == 1) {
    const bool isArray = text.name == "array";
    if (isArray && (!topLevel || inSequence)) {
      error = "an array<T> is generated only as a parameter of its own, not inside another type: " +
              out.spelling;
      return false;
    }
    out.kind = isArray ? TypeKind::Array : TypeKind::Vector;
    out.maxLength = isArray ? MaxArrayLength : MaxVectorLength;
    out.element = std::make_shared<PropertyType>();
    return resolveType(program,
                       parseTypeText(text.arguments[0]),
                       namespacePrefix,
                       true,
                       false,
                       *out.element,
                       error);
  }
  if (text.arguments.empty()) {
    if (const Definition *definition = findDefinition(program, text.name, namespacePrefix)) {
      std::vector<std::string> entries;
      if (enumEntries(*definition, entries)) {
        out.kind = TypeKind::Enum;
        out.entries = std::move(entries);
        return true;
      }
      const bool isStruct = std::any_of(definition->transforms.begin(),
                                        definition->transforms.end(),
                                        [](const Transform &t) { return t.name == "struct"; });
      if (isStruct && definition->templateArgs.empty()) {
        out.kind = TypeKind::Struct;
        for (const Expr &statement : definition->statements) {
          if (!statement.isBinding || hasTransform(statement, "static")) {
            continue;
          }
          TypeText fieldType;
          if (!bindingType(statement, fieldType)) {
            error = "a field of " + definition->fullPath + " has no type: " + statement.name();
            return false;
          }
          auto field = std::make_shared<PropertyType>();
          if (!resolveType(program,
                           fieldType,
                           definition->namespacePrefix,
                           inSequence,
                           false,
                           *field,
                           error)) {
            return false;
          }
          out.fields.emplace_back(statement.name(), std::move(field));
        }
        return true;
      }
    }
  }
  error = "property test parameters take integers, bool, enums, structs of those, and vector<T> or "
          "array<T> of those: " +
          out.spelling;
  return false;
}

// -- source generation ------------------------------------------------------------------------------------------------

class SourceBuilder {
public:
  std::string slot(size_t index) {
    return "s" + std::to_string(index);
  }

  // Emits the statements that build a value of `type` from the slots at and after `nextSlot_`, and returns the
  // expression that names it.
  std::string build(const PropertyType &type) {
    switch (type.kind) {
    case TypeKind::Integer: {
      const std::string slotName = slot(nextSlot_++);
      return type.spelling == "i64" ? slotName : "convert<" + type.spelling + ">(" + slotName + ")";
    }
    case TypeKind::Bool:
      return "not_equal(" + slot(nextSlot_++) + ", 0i64)";
    case TypeKind::Enum: {
      const std::string slotName = slot(nextSlot_++);
      const std::string local = temp();
      line("[" + type.spelling + " mut] " + local + "{" + type.spelling + "." +
           type.entries.front() + "}");
      for (size_t i = 1; i < type.entries.size(); ++i) {
        line("if(equal(" + slotName + ", " + std::to_string(i) + "i64)) { assign(" + local + ", " +
             type.spelling + "." + type.entries[i] + ") }");
      }
      return local;
    }
    case TypeKind::Struct: {
      std::string text = type.spelling + "{";
      for (size_t i = 0; i < type.fields.size(); ++i) {
        text += (i == 0 ? "" : ", ") + build(*type.fields[i].second);
      }
      return text + "}";
    }
    case TypeKind::Vector: {
      const std::string lengthSlot = slot(nextSlot_++);
      const std::string local = temp();
      line("[" + type.spelling + " mut] " + local + "{}");
      for (int i = 0; i < type.maxLength; ++i) {
        const std::string element = temp();
        const std::string expression = build(*type.element);
        line("[" + type.element->spelling + "] " + element + "{" + expression + "}");
        line("if(greater_than(" + lengthSlot + ", " + std::to_string(i) + "i64)) { push(" + local +
             ", " + element + ") }");
      }
      return local;
    }
    case TypeKind::Array:
      // Built by buildArray: the call has one branch per length.
      return {};
    }
    return {};
  }

  // An array parameter: the slot of its length and the names of its `maxLength` element locals.
  struct ArrayShape {
    std::string lengthSlot;
    std::vector<std::string> elements;
    std::string spelling;
  };

  ArrayShape buildArray(const PropertyType &type) {
    ArrayShape shape;
    shape.lengthSlot = slot(nextSlot_++);
    shape.spelling = type.spelling;
    for (int i = 0; i < type.maxLength; ++i) {
      const std::string element = temp();
      const std::string expression = build(*type.element);
      line("[" + type.element->spelling + "] " + element + "{" + expression + "}");
      shape.elements.push_back(element);
    }
    return shape;
  }

  void line(const std::string &text) {
    body_ += "  " + text + "\n";
  }
  const std::string &body() const {
    return body_;
  }
  size_t slotsUsed() const {
    return nextSlot_;
  }

private:
  std::string temp() {
    return "t" + std::to_string(nextTemp_++);
  }

  std::string body_;
  size_t nextSlot_ = 0;
  size_t nextTemp_ = 0;
};

} // namespace

int64_t sentinelValue(size_t index) {
  return SentinelBase + static_cast<int64_t>(index);
}

size_t totalSlots(const std::vector<PropertyParameter> &parameters) {
  size_t total = 0;
  for (const PropertyParameter &parameter : parameters) {
    total += slotCount(parameter.type);
  }
  return total;
}

std::string entryPathFor(const Definition &test) {
  const size_t slash = test.fullPath.rfind('/');
  return (slash == std::string::npos ? std::string() : test.fullPath.substr(0, slash)) +
         "/__property_entry";
}

bool resolveProperty(const Program &program,
                     const Definition &test,
                     std::vector<PropertyParameter> &parameters,
                     bool &returnsVoid,
                     std::string &error,
                     bool ignoreReturn) {
  if (!test.templateArgs.empty()) {
    error = "a property test cannot be generic: " + test.fullPath;
    return false;
  }
  returnsVoid = true;
  for (const Transform &transform : test.transforms) {
    if (ignoreReturn) {
      break;
    }
    std::string returned;
    if (transform.name == "void") {
      returned = "void";
    } else if (transform.name == "return" && transform.templateArgs.size() == 1) {
      returned = transform.templateArgs.front();
    } else {
      continue;
    }
    if (returned == "void") {
      returnsVoid = true;
    } else if (returned == "i32" || returned == "int") {
      returnsVoid = false;
    } else {
      error = "a property test returns void or i32, not " + returned + ": " + test.fullPath;
      return false;
    }
  }
  size_t arrays = 0;
  for (const Expr &parameter : test.parameters) {
    TypeText text;
    if (!bindingType(parameter, text)) {
      error = "a parameter of " + test.fullPath + " has no type: " + parameter.name();
      return false;
    }
    PropertyParameter resolved;
    resolved.name = parameter.name();
    if (!resolveType(program, text, test.namespacePrefix, false, true, resolved.type, error)) {
      error += " (parameter " + parameter.name() + " of " + test.fullPath + ")";
      return false;
    }
    if (resolved.type.kind == TypeKind::Array) {
      ++arrays;
    }
    parameters.push_back(std::move(resolved));
  }
  if (arrays > 2) {
    error = "a property test takes at most two array<T> parameters: " + test.fullPath;
    return false;
  }
  return true;
}

// -- precondition ranges ----------------------------------------------------------------------------------------------

namespace {

// `name(arg, arg)` -> name and arguments; false when the text is not that shape.
bool parseCall(const std::string &raw, std::string &name, std::vector<std::string> &arguments) {
  const std::string text = trim(raw);
  const size_t open = text.find('(');
  if (open == std::string::npos || text.back() != ')') {
    return false;
  }
  name = trim(text.substr(0, open));
  arguments = splitTopLevel(text.substr(open + 1, text.size() - open - 2));
  return true;
}

// `-3`, `0i32`, `7u8` -> the number.
bool parseNumber(const std::string &raw, int64_t &value) {
  const std::string text = trim(raw);
  size_t end = 0;
  if (text.empty()) {
    return false;
  }
  try {
    value = std::stoll(text, &end);
  } catch (...) {
    return false;
  }
  const std::string suffix = text.substr(end);
  return suffix.empty() || suffix == "i8" || suffix == "i16" || suffix == "i32" ||
         suffix == "i64" || suffix == "u8" || suffix == "u16" || suffix == "u32" || suffix == "u64";
}

void narrow(std::vector<PropertyParameter> &parameters, const std::string &clause) {
  std::string name;
  std::vector<std::string> arguments;
  if (!parseCall(clause, name, arguments)) {
    return;
  }
  if (name == "and") {
    for (const std::string &argument : arguments) {
      narrow(parameters, argument);
    }
    return;
  }
  if (arguments.size() != 2) {
    return;
  }
  bool parameterOnLeft = true;
  int64_t number = 0;
  std::string parameterName = arguments[0];
  if (!parseNumber(arguments[1], number)) {
    if (!parseNumber(arguments[0], number)) {
      return;
    }
    parameterOnLeft = false;
    parameterName = arguments[1];
  }
  for (PropertyParameter &parameter : parameters) {
    if (parameter.name != parameterName || parameter.type.kind != TypeKind::Integer) {
      continue;
    }
    std::string relation = name;
    if (!parameterOnLeft) {
      relation = name == "greater_than"    ? "less_than"
                 : name == "greater_equal" ? "less_equal"
                 : name == "less_than"     ? "greater_than"
                 : name == "less_equal"    ? "greater_equal"
                                           : name;
    }
    int64_t &low = parameter.type.minimum;
    int64_t &high = parameter.type.maximum;
    if (relation == "greater_than" && number < high) {
      low = std::max(low, number + 1);
    } else if (relation == "greater_equal") {
      low = std::max(low, number);
    } else if (relation == "less_than" && number > low) {
      high = std::min(high, number - 1);
    } else if (relation == "less_equal") {
      high = std::min(high, number);
    } else if (relation == "equal") {
      low = std::max(low, number);
      high = std::min(high, number);
    }
    if (low > high) {
      // A range that admits nothing: leave the type's own range, and let the precondition discard every draw.
      low = std::min(low, high);
      high = low;
    }
  }
}

} // namespace

void narrowByRequirements(const Definition &test, std::vector<PropertyParameter> &parameters) {
  for (const Transform &transform : test.transforms) {
    if (transform.name != "require") {
      continue;
    }
    for (const std::string &argument : transform.arguments) {
      narrow(parameters, argument);
    }
  }
  // A clause that joins comparisons (`n > 0 && n < 10`) is a generated check function; its text is the clause.
  for (const ContractClause &clause : test.contractClauses) {
    if (!clause.postcondition) {
      narrow(parameters, clause.text);
    }
  }
}

std::string generateEntrySource(const Definition &test,
                                const std::vector<PropertyParameter> &parameters,
                                bool returnsVoid) {
  SourceBuilder builder;
  struct Argument {
    std::string expression;
    SourceBuilder::ArrayShape array;
    bool isArray = false;
  };
  std::vector<Argument> arguments;
  for (const PropertyParameter &parameter : parameters) {
    Argument argument;
    if (parameter.type.kind == TypeKind::Array) {
      argument.isArray = true;
      argument.array = builder.buildArray(parameter.type);
    } else {
      argument.expression = builder.build(parameter.type);
    }
    arguments.push_back(std::move(argument));
  }
  std::set<std::string> effects = {"heap_alloc", "io_out"};
  for (const Transform &transform : test.transforms) {
    if (transform.name == "effects") {
      for (const std::string &effect : transform.arguments) {
        if (effect != "none") {
          effects.insert(effect);
        }
      }
    }
  }
  std::string effectList;
  for (const std::string &effect : effects) {
    effectList += (effectList.empty() ? "" : ", ") + effect;
  }
  // The call, once for each combination of the lengths of the array parameters.
  std::vector<size_t> arrayArguments;
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (arguments[i].isArray) {
      arrayArguments.push_back(i);
    }
  }
  auto callText = [&](const std::vector<int> &lengths) {
    std::string text = test.fullPath + "(";
    size_t arrayIndex = 0;
    for (size_t i = 0; i < arguments.size(); ++i) {
      text += i == 0 ? "" : ", ";
      if (!arguments[i].isArray) {
        text += arguments[i].expression;
        continue;
      }
      const int length = lengths[arrayIndex++];
      text += arguments[i].array.spelling + "(";
      for (int e = 0; e < length; ++e) {
        text += (e == 0 ? "" : ", ") + arguments[i].array.elements[static_cast<size_t>(e)];
      }
      text += ")";
    }
    return text + ")";
  };
  auto emitCall = [&](const std::vector<int> &lengths, const std::string &indent) {
    if (returnsVoid) {
      builder.line(indent + callText(lengths));
      builder.line(indent + "return(0)");
    } else {
      builder.line(indent + "return(" + callText(lengths) + ")");
    }
  };
  if (arrayArguments.empty()) {
    emitCall({}, "");
  } else {
    std::vector<int> lengths(arrayArguments.size(), 0);
    while (true) {
      std::string condition;
      for (size_t i = 0; i < arrayArguments.size(); ++i) {
        const std::string term = "equal(" + arguments[arrayArguments[i]].array.lengthSlot + ", " +
                                 std::to_string(lengths[i]) + "i64)";
        condition = condition.empty() ? term : "and(" + condition + ", " + term + ")";
      }
      builder.line("if(" + condition + ") {");
      emitCall(lengths, "  ");
      builder.line("}");
      size_t position = 0;
      while (position < lengths.size() && ++lengths[position] > MaxArrayLength) {
        lengths[position] = 0;
        ++position;
      }
      if (position == lengths.size()) {
        break;
      }
    }
    builder.line("return(1)");
  }
  std::string source =
      "\n[return<int> effects(" + effectList + ")]\n" + entryPathFor(test) + "() {\n";
  for (size_t i = 0; i < builder.slotsUsed(); ++i) {
    source += "  [i64] " + builder.slot(i) + "{" + std::to_string(sentinelValue(i)) + "i64}\n";
  }
  source += builder.body();
  source += "}\n";
  return source;
}

} // namespace primec::property
