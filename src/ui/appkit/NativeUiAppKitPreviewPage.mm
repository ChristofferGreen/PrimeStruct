#include "NativeUiAppKitPreviewPage.h"

namespace primec::ui::appkit {

namespace {

// The JavaScript string literal for text: a top-level JSON array holds any string, and its one element, without the
// brackets, is the literal.
NSString *stringLiteral(const std::string &text) {
  NSString *string = [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding];
  if (string == nil) {
    string = @"";
  }
  NSData *json = [NSJSONSerialization dataWithJSONObject:@[ string ] options:0 error:nil];
  NSString *array = json != nil ? [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding] : nil;
  if (array.length < 2) {
    return @"\"\"";
  }
  return [array substringWithRange:NSMakeRange(1, array.length - 2)];
}

} // namespace

NSString *previewBodyScript(const std::string &bodyHtml) {
  return [NSString stringWithFormat:@"document.body.innerHTML=%@;1", stringLiteral(bodyHtml)];
}

NSString *previewPatchScript(const primec::ui::BodyPatch &patch, size_t blockCount) {
  std::string inserted;
  for (const std::string &block : patch.insert) {
    inserted += block;
  }
  // A removed block takes the whitespace after it along, so edits do not leave text nodes behind.
  return [NSString
      stringWithFormat:@"(function(f,r,h,b,d,n){var B=document.body,c=B.children;if(c.length!==n)return 0;"
                       @"for(var i=0;i<r;i++){var e=c[f],t=e.nextSibling;"
                       @"if(t&&t.nodeType===3&&!t.data.trim())B.removeChild(t);B.removeChild(e);}"
                       @"if(h){var m=document.createElement('template');m.innerHTML=h;B.insertBefore(m.content,c[f]||null);}"
                       @"if(d){for(var i=c.length-b;i<c.length;i++){var s=[c[i]].concat([].slice.call("
                       @"c[i].querySelectorAll('[data-line]')));s.forEach(function(x){"
                       @"if(x.hasAttribute('data-line'))x.setAttribute('data-line',+x.getAttribute('data-line')+d);});}}"
                       @"return 1;})(%zu,%zu,%@,%zu,%ld,%zu)",
                       patch.keepFront, patch.removeCount, stringLiteral(inserted), patch.keepBack, patch.lineShift,
                       blockCount];
}

} // namespace primec::ui::appkit
