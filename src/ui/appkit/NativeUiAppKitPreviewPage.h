#pragma once

// The scripts that change the markdown preview's loaded page in place, so an edit does not load a new document into
// the web content process.

#import <Foundation/Foundation.h>

#include "primec/ui/MarkdownPatch.h"

#include <string>

namespace primec::ui::appkit {

// JavaScript that sets the page's body to `bodyHtml` (the HTML between <body> and </body>). The HTML travels as a
// JSON string literal, so no character of it can end the literal or run as script. The script's value is `1`, never
// the HTML, so the reply to it is small.
NSString *previewBodyScript(const std::string &bodyHtml);

// JavaScript that applies a patch to a page whose body has `blockCount` top-level elements: it removes the blocks the
// patch replaces, inserts the new ones and shifts the data-line numbers of the kept back blocks. Its value is 1 when
// it applied, 0 when the page's body is not what the patch was planned against (the caller then replaces the body).
NSString *previewPatchScript(const primec::ui::BodyPatch &patch, size_t blockCount);

} // namespace primec::ui::appkit
