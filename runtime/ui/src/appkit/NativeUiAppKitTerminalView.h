#pragma once

// Native AppKit custom flipped NSView (`PSTerminalView`) rendering a `primec::ui::TerminalScreen`
// with an IDE Dark Mode ANSI-16/256/TrueColor palette, selection, scrollback, and keyboard input.

#import <AppKit/AppKit.h>

#include "primec/ui/TerminalScreen.h"

#include <cstdint>
#include <functional>
#include <string_view>

@interface PSTerminalView : NSView
@property(nonatomic) uint64_t handle;
@property(nonatomic) primec::ui::TerminalScreen *screen;
@property(nonatomic) std::function<bool()> isRunningQuery;
@property(nonatomic) std::function<void(std::string_view)> inputSink;
@property(nonatomic) std::function<void(int, int, NSSize)> resizeSink;
@property(nonatomic) CGFloat cellWidth;
@property(nonatomic) CGFloat cellHeight;
@property(nonatomic) CGFloat fontAscent;
@property(nonatomic) int scrollOffset;
@property(nonatomic) BOOL hasActiveSelection;
@property(nonatomic) int selAnchorRow;
@property(nonatomic) int selAnchorCol;
@property(nonatomic) int selEndRow;
@property(nonatomic) int selEndCol;
- (void)computeGridRows:(int *)outRows cols:(int *)outCols forSize:(NSSize)size;
- (void)notifyOutputArrived:(int)previousScrollback;
- (void)clearSelection;
- (IBAction)copy:(id)sender;
- (IBAction)paste:(id)sender;
- (IBAction)selectAll:(id)sender;
@end
