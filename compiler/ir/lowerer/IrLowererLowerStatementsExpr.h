#include "primec/support/CollectionHelperNames.h"
        if (const std::optional<bool> directCallResult =
                ir_lowerer::tryLowerDirectDefinitionCall(directDefinitionCallServices, expr, localsIn);
            directCallResult.has_value()) {
          return *directCallResult;
        }
        if (const std::optional<bool> countAccessResult =
                ir_lowerer::tryLowerCountAccessCall(countAccessServices, expr, localsIn);
            countAccessResult.has_value()) {
          return *countAccessResult;
        }
        if (const std::optional<bool> methodCallResult =
                ir_lowerer::tryLowerMethodDefinitionCall(methodDefinitionCallServices, expr, localsIn);
            methodCallResult.has_value()) {
          return *methodCallResult;
        }
        return ir_lowerer::lowerCollectionAccessCall(collectionAccessServices, expr, localsIn);
      }
      default:
      error = "native backend only supports literals, names, and calls";
      return false;
    }
  };
