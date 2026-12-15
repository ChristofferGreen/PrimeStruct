// Calendar and compact-stepper date pickers (`NSDatePicker`) for the AppKit backend.

#include "NativeUiAppKitState.h"

#include <cstdio>
#include <ctime>
#include <string>

using namespace primec::ui::appkit::detail;

@interface PSDatePickerTarget : NSObject
@property(nonatomic) uint64_t handle;
@property(nonatomic) BOOL quiet;
- (void)dateChanged:(id)sender;
@end

@implementation PSDatePickerTarget
- (void)dateChanged:(id)sender {
  if (self.quiet) {
    return;
  }
  const uint64_t control = handleOf(sender);
  if (control != 0) {
    enqueue(PS_UI_EVENT_CONTROL_CHANGED, windowOfControl(control), control);
  }
}
@end

namespace {

bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && isLeapYear(year)) {
    return 29;
  }
  return kDays[month - 1];
}

bool parseIsoDate(const char *isoDate, int *outYear, int *outMonth, int *outDay) {
  if (isoDate == nullptr) {
    return false;
  }
  for (int i = 0; i < 10; ++i) {
    const char ch = isoDate[i];
    if (ch == '\0') {
      return false;
    }
    if (i == 4 || i == 7) {
      if (ch != '-') {
        return false;
      }
    } else if (ch < '0' || ch > '9') {
      return false;
    }
  }
  if (isoDate[10] != '\0') {
    return false;
  }
  const int year = (isoDate[0] - '0') * 1000 + (isoDate[1] - '0') * 100 + (isoDate[2] - '0') * 10 +
                   (isoDate[3] - '0');
  const int month = (isoDate[5] - '0') * 10 + (isoDate[6] - '0');
  const int day = (isoDate[8] - '0') * 10 + (isoDate[9] - '0');
  if (year < 1 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month)) {
    return false;
  }
  if (outYear != nullptr) {
    *outYear = year;
  }
  if (outMonth != nullptr) {
    *outMonth = month;
  }
  if (outDay != nullptr) {
    *outDay = day;
  }
  return true;
}

void localTodayYMD(int *outYear, int *outMonth, int *outDay) {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  *outYear = local.tm_year + 1900;
  *outMonth = local.tm_mon + 1;
  *outDay = local.tm_mday;
}

NSDate *dateFromYMD(NSCalendar *calendar, int year, int month, int day) {
  NSDateComponents *comps = [[NSDateComponents alloc] init];
  comps.calendar = calendar;
  comps.timeZone = NSTimeZone.localTimeZone;
  comps.year = year;
  comps.month = month;
  comps.day = day;
  // Midday avoids DST transition or midnight boundary shifts across calendar conversions.
  comps.hour = 12;
  comps.minute = 0;
  comps.second = 0;
  return [calendar dateFromComponents:comps];
}

} // namespace

extern "C" {

uint64_t
ps_ui_date_picker_create(uint64_t parent, const char *initialIsoDate, bool graphicalCalendar) {
  requireOwnerThread("ps_ui_date_picker_create");
  if (!usable() || !validWidgetParent(parent)) {
    return 0;
  }
  int year = 0;
  int month = 0;
  int day = 0;
  if (!parseIsoDate(initialIsoDate, &year, &month, &day)) {
    localTodayYMD(&year, &month, &day);
  }
  NSCalendar *calendar =
      [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
  calendar.timeZone = NSTimeZone.localTimeZone;

  NSDatePicker *picker = [[NSDatePicker alloc] initWithFrame:NSZeroRect];
  picker.calendar = calendar;
  picker.timeZone = NSTimeZone.localTimeZone;
  picker.datePickerMode = NSDatePickerModeSingle;
  picker.datePickerElements = NSDatePickerElementFlagYearMonthDay;
  picker.datePickerStyle =
      graphicalCalendar ? NSDatePickerStyleClockAndCalendar : NSDatePickerStyleTextFieldAndStepper;
  picker.dateValue = dateFromYMD(calendar, year, month, day);
  [picker sizeToFit];
  [picker setContentHuggingPriority:NSLayoutPriorityRequired
                     forOrientation:NSLayoutConstraintOrientationHorizontal];
  [picker setContentHuggingPriority:NSLayoutPriorityRequired
                     forOrientation:NSLayoutConstraintOrientationVertical];
  [picker setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
  [picker setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                   forOrientation:NSLayoutConstraintOrientationVertical];

  PSDatePickerTarget *target = [[PSDatePickerTarget alloc] init];
  picker.target = target;
  picker.action = @selector(dateChanged:);

  const uint64_t handle = createControl(ControlInfo::Kind::DatePicker, picker);
  target.handle = handle;
  state().controls[handle].model = target;
  attachWidgetToParent(handle, parent);
  return handle;
}

const char *ps_ui_date_picker_get_date(uint64_t picker) {
  requireOwnerThread("ps_ui_date_picker_get_date");
  State &s = state();
  ControlInfo *info = controlOfKind(picker, ControlInfo::Kind::DatePicker);
  if (info == nullptr) {
    s.returnedText.clear();
    return s.returnedText.c_str();
  }
  NSDatePicker *dp = (NSDatePicker *)info->view;
  NSCalendar *calendar = dp.calendar;
  if (calendar == nil) {
    calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
  }
  calendar.timeZone = NSTimeZone.localTimeZone;
  NSDateComponents *comps =
      [calendar components:(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay)
                  fromDate:dp.dateValue];
  char buffer[32];
  std::snprintf(buffer,
                sizeof(buffer),
                "%04ld-%02ld-%02ld",
                static_cast<long>(comps.year),
                static_cast<long>(comps.month),
                static_cast<long>(comps.day));
  s.returnedText = buffer;
  return s.returnedText.c_str();
}

bool ps_ui_date_picker_set_date(uint64_t picker, const char *isoDate) {
  requireOwnerThread("ps_ui_date_picker_set_date");
  ControlInfo *info = controlOfKind(picker, ControlInfo::Kind::DatePicker);
  int year = 0;
  int month = 0;
  int day = 0;
  if (info == nullptr || !parseIsoDate(isoDate, &year, &month, &day)) {
    return false;
  }
  NSDatePicker *dp = (NSDatePicker *)info->view;
  NSCalendar *calendar = dp.calendar;
  if (calendar == nil) {
    calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    calendar.timeZone = NSTimeZone.localTimeZone;
  }
  PSDatePickerTarget *target = (PSDatePickerTarget *)info->model;
  if (target != nil) {
    target.quiet = YES;
  }
  dp.dateValue = dateFromYMD(calendar, year, month, day);
  if (target != nil) {
    target.quiet = NO;
  }
  return true;
}

} // extern "C"
