// Media tags, media scans and HTTP requests of the AppKit backend (PS_UI_FEATURE_AUDIO, PS_UI_FEATURE_HTTP,
// NativeUi.h). Tags come from AVFoundation's metadata of the file (ID3, iTunes, Vorbis comments), with the file's
// name and folders filling what is missing; a scan walks a folder on a background queue and posts each file it reads.
// Requests run on NSURLSession and post their end on the main queue.

#include "NativeUiAppKitState.h"

#import <AVFoundation/AVFoundation.h>

#include <cmath>
#include <string>

using namespace primec::ui::appkit::detail;

namespace {

NSSet<NSString *> *playableExtensions() {
  static NSSet<NSString *> *extensions =
      [NSSet setWithArray:@[ @"mp3", @"flac", @"m4a", @"aac", @"wav", @"aiff", @"aif", @"alac", @"caf", @"opus" ]];
  return extensions;
}

NSString *stringOf(AVMetadataItem *item) {
  if (item.stringValue.length > 0) {
    return item.stringValue;
  }
  if (item.numberValue != nil) {
    return item.numberValue.stringValue;
  }
  return nil;
}

// The first number of a text such as "3/12" or "2009-05-01".
NSString *leadingNumber(NSString *text) {
  NSScanner *scanner = [NSScanner scannerWithString:text];
  NSInteger value = 0;
  return [scanner scanInteger:&value] ? [NSString stringWithFormat:@"%ld", (long)value] : nil;
}

// The number after the '/' of "3/12".
NSString *countAfterSlash(NSString *text) {
  const NSRange slash = [text rangeOfString:@"/"];
  return slash.location == NSNotFound ? nil : leadingNumber([text substringFromIndex:slash.location + 1]);
}

NSString *formatName(FourCharCode code) {
  switch (code) {
  case 'fLaC':
  case 'flac':
    return @"FLAC";
  case '.mp3':
  case '.mp2':
    return @"MP3";
  case 'aac ':
  case 'aach':
  case 'aacp':
    return @"AAC";
  case 'alac':
    return @"ALAC";
  case 'lpcm':
    return @"PCM";
  case 'opus':
    return @"Opus";
  default:
    return nil;
  }
}

std::string field(NSString *text) {
  if (text.length == 0) {
    return {};
  }
  std::string out = text.UTF8String;
  for (char &ch : out) {
    if (ch == '\x1f' || ch == '\n' || ch == '\r') {
      ch = ' ';
    }
  }
  return out;
}

// The record of ps_ui_media_tags; "" for a file that is not playable audio.
std::string recordOf(NSString *path) {
  if (![playableExtensions() containsObject:path.pathExtension.lowercaseString]) {
    return {};
  }
  NSURL *url = [NSURL fileURLWithPath:path];
  AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url options:@{AVURLAssetPreferPreciseDurationAndTimingKey : @NO}];
  AVAssetTrack *track = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
  if (track == nil) {
    return {};
  }
  NSString *title = nil, *artist = nil, *album = nil, *albumArtist = nil, *year = nil, *genre = nil;
  NSString *trackNumber = nil, *trackCount = nil, *disc = nil;
  for (AVMetadataItem *item in asset.commonMetadata) {
    NSString *value = stringOf(item);
    if (value == nil) {
      continue;
    }
    if ([item.commonKey isEqualToString:AVMetadataCommonKeyTitle]) {
      title = title ?: value;
    } else if ([item.commonKey isEqualToString:AVMetadataCommonKeyArtist]) {
      artist = artist ?: value;
    } else if ([item.commonKey isEqualToString:AVMetadataCommonKeyAlbumName]) {
      album = album ?: value;
    } else if ([item.commonKey isEqualToString:AVMetadataCommonKeyCreationDate]) {
      year = year ?: leadingNumber(value);
    } else if ([item.commonKey isEqualToString:AVMetadataCommonKeyType]) {
      genre = genre ?: value;
    }
  }
  for (NSString *format in asset.availableMetadataFormats) {
    for (AVMetadataItem *item in [asset metadataForFormat:format]) {
      NSString *key = [item.key isKindOfClass:NSString.class] ? [(NSString *)item.key uppercaseString] : nil;
      if (key == nil && [item.key isKindOfClass:NSNumber.class]) {
        const uint32_t code = [(NSNumber *)item.key unsignedIntValue];
        const char chars[5] = {static_cast<char>(code >> 24), static_cast<char>(code >> 16),
                               static_cast<char>(code >> 8), static_cast<char>(code), 0};
        key = [[NSString alloc] initWithBytes:chars length:4 encoding:NSMacOSRomanStringEncoding].uppercaseString;
      }
      if (key == nil) {
        continue;
      }
      NSString *value = stringOf(item);
      if ([key isEqualToString:@"TRKN"] || [key isEqualToString:@"DISK"]) {
        // iTunes: big-endian 16-bit number and count at bytes 2 and 4.
        NSData *data = item.dataValue;
        if (data.length >= 6) {
          const auto *bytes = static_cast<const uint8_t *>(data.bytes);
          const int number = (bytes[2] << 8) | bytes[3];
          const int count = (bytes[4] << 8) | bytes[5];
          if ([key isEqualToString:@"TRKN"]) {
            trackNumber = trackNumber ?: (number > 0 ? [NSString stringWithFormat:@"%d", number] : nil);
            trackCount = trackCount ?: (count > 0 ? [NSString stringWithFormat:@"%d", count] : nil);
          } else {
            disc = disc ?: (number > 0 ? [NSString stringWithFormat:@"%d", number] : nil);
          }
        }
        continue;
      }
      if (value == nil) {
        continue;
      }
      if ([key isEqualToString:@"TRACKNUMBER"] || [key isEqualToString:@"TRCK"] || [key isEqualToString:@"TRK"]) {
        trackNumber = trackNumber ?: leadingNumber(value);
        trackCount = trackCount ?: countAfterSlash(value);
      } else if ([key isEqualToString:@"TRACKTOTAL"] || [key isEqualToString:@"TOTALTRACKS"]) {
        trackCount = trackCount ?: leadingNumber(value);
      } else if ([key isEqualToString:@"DISCNUMBER"] || [key isEqualToString:@"TPOS"]) {
        disc = disc ?: leadingNumber(value);
      } else if ([key isEqualToString:@"DATE"] || [key isEqualToString:@"YEAR"] || [key isEqualToString:@"TYER"] ||
                 [key isEqualToString:@"TDRC"] || [key isEqualToString:@"©DAY"] || [key isEqualToString:@"TYE"]) {
        year = year ?: leadingNumber(value);
      } else if ([key isEqualToString:@"GENRE"] || [key isEqualToString:@"TCON"] || [key isEqualToString:@"©GEN"]) {
        genre = genre ?: value;
      } else if ([key isEqualToString:@"ALBUMARTIST"] || [key isEqualToString:@"ALBUM ARTIST"] ||
                 [key isEqualToString:@"TPE2"] || [key isEqualToString:@"AART"]) {
        albumArtist = albumArtist ?: value;
      } else if ([key isEqualToString:@"TITLE"] || [key isEqualToString:@"TIT2"]) {
        title = title ?: value;
      } else if ([key isEqualToString:@"ARTIST"] || [key isEqualToString:@"TPE1"]) {
        artist = artist ?: value;
      } else if ([key isEqualToString:@"ALBUM"] || [key isEqualToString:@"TALB"]) {
        album = album ?: value;
      }
    }
  }
  // The name and folders fill in what the tags leave out: "01 - Title.flac" in "Artist/Album/".
  NSString *stem = path.lastPathComponent.stringByDeletingPathExtension;
  NSScanner *scanner = [NSScanner scannerWithString:stem];
  NSInteger leading = 0;
  if ([scanner scanInteger:&leading]) {
    trackNumber = trackNumber ?: [NSString stringWithFormat:@"%ld", (long)leading];
    stem = [[stem substringFromIndex:scanner.scanLocation]
        stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" -._"]];
  }
  title = title ?: stem;
  album = album ?: path.stringByDeletingLastPathComponent.lastPathComponent;
  artist = artist ?: path.stringByDeletingLastPathComponent.stringByDeletingLastPathComponent.lastPathComponent;
  NSString *format = nil;
  double sampleRate = 0;
  id description = track.formatDescriptions.firstObject;
  if (description != nil) {
    auto audio = (__bridge CMAudioFormatDescriptionRef)description;
    format = formatName(CMFormatDescriptionGetMediaSubType(audio));
    if (const AudioStreamBasicDescription *basic = CMAudioFormatDescriptionGetStreamBasicDescription(audio)) {
      sampleRate = basic->mSampleRate;
    }
  }
  format = format ?: path.pathExtension.uppercaseString;
  const double duration = CMTimeGetSeconds(asset.duration);
  double bitrate = track.estimatedDataRate / 1000.0;
  if (bitrate <= 0 && std::isfinite(duration) && duration > 0) {
    // AVFoundation estimates no rate for FLAC: the file's size over its length is close, the pictures aside.
    NSNumber *size = [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil][NSFileSize];
    bitrate = size.doubleValue * 8.0 / duration / 1000.0;
  }
  const std::string us = "\x1f";
  std::string record = path.UTF8String;
  for (const std::string &part :
       {field(title), field(artist), field(album), field(albumArtist), field(year), field(genre), field(trackNumber),
        field(trackCount), field(disc),
        std::isfinite(duration) && duration > 0 ? std::to_string(duration) : std::string(), field(format),
        sampleRate > 0 ? std::to_string(static_cast<int>(sampleRate)) : std::string(),
        bitrate > 0 ? std::to_string(static_cast<int>(bitrate + 0.5)) : std::string()}) {
    record += us + part;
  }
  return record;
}

void post(int32_t kind, uint64_t widget, int32_t command, std::string text) {
  dispatch_async(dispatch_get_main_queue(), ^{
    PendingEvent event;
    event.kind = kind;
    event.widget = widget;
    event.command = command;
    event.text = text;
    state().pending.push_back(event);
    wakeEventLoop();
  });
}

// The seconds a request waits for the server (ps_ui_http_set_timeout).
double &requestTimeout() {
  static double seconds = 30;
  return seconds;
}

NSMutableURLRequest *requestOf(const char *url, const char *headers) {
  NSURL *target = [NSURL URLWithString:toNSString(url)];
  if (target == nil || !([target.scheme isEqualToString:@"http"] || [target.scheme isEqualToString:@"https"])) {
    return nil;
  }
  NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:target];
  request.timeoutInterval = requestTimeout();
  for (NSString *line in [toNSString(headers) componentsSeparatedByString:@"\n"]) {
    const NSRange colon = [line rangeOfString:@":"];
    if (colon.location == NSNotFound) {
      continue;
    }
    NSCharacterSet *space = NSCharacterSet.whitespaceCharacterSet;
    [request setValue:[[line substringFromIndex:colon.location + 1] stringByTrimmingCharactersInSet:space]
        forHTTPHeaderField:[[line substringToIndex:colon.location] stringByTrimmingCharactersInSet:space]];
  }
  return request;
}

int32_t statusOf(NSURLResponse *response, NSError *error) {
  if (error != nil || ![response isKindOfClass:NSHTTPURLResponse.class]) {
    return 0;
  }
  return static_cast<int32_t>(((NSHTTPURLResponse *)response).statusCode);
}

// Sends `request`; its answer's body comes back as PS_UI_EVENT_HTTP of the request this returns.
uint64_t startRequest(NSURLRequest *request) {
  const uint64_t handle = state().nextHandle++;
  NSURLSessionDataTask *task = [NSURLSession.sharedSession
      dataTaskWithRequest:request
        completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
          std::string body;
          if (data.length > 0) {
            body.assign(static_cast<const char *>(data.bytes), data.length);
          }
          post(PS_UI_EVENT_HTTP, handle, statusOf(response, error), std::move(body));
        }];
  [task resume];
  return handle;
}

} // namespace

extern "C" {

const char *ps_ui_media_tags(const char *path) {
  requireOwnerThread("ps_ui_media_tags");
  State &s = state();
  s.returnedText.clear();
  if (usable() && path != nullptr && *path != '\0') {
    @autoreleasepool {
      s.returnedText = recordOf(toNSString(path));
    }
  }
  return s.returnedText.c_str();
}

bool ps_ui_media_artwork(const char *path, const char *imagePath) {
  const State &s = state();
  if (!s.initialized.load(std::memory_order_acquire) ||
      s.quitting.load(std::memory_order_acquire) || path == nullptr ||
      imagePath == nullptr || *imagePath == '\0') {
    return false;
  }
  @autoreleasepool {
    AVURLAsset *asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:toNSString(path)] options:nil];
    for (AVMetadataItem *item in [AVMetadataItem metadataItemsFromArray:asset.commonMetadata
                                                                withKey:AVMetadataCommonKeyArtwork
                                                               keySpace:AVMetadataKeySpaceCommon]) {
      NSData *data = item.dataValue;
      if (data.length == 0) {
        continue;
      }
      NSString *target = toNSString(imagePath);
      [NSFileManager.defaultManager createDirectoryAtPath:target.stringByDeletingLastPathComponent
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
      return [data writeToFile:target atomically:YES];
    }
  }
  return false;
}

uint64_t ps_ui_media_scan(const char *folder) {
  requireOwnerThread("ps_ui_media_scan");
  BOOL isFolder = NO;
  NSString *root = toNSString(folder);
  if (!usable() || folder == nullptr || ![NSFileManager.defaultManager fileExistsAtPath:root isDirectory:&isFolder] ||
      !isFolder) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    int32_t found = 0;
    NSDirectoryEnumerator<NSURL *> *walk =
        [NSFileManager.defaultManager enumeratorAtURL:[NSURL fileURLWithPath:root]
                           includingPropertiesForKeys:@[ NSURLIsRegularFileKey ]
                                              options:NSDirectoryEnumerationSkipsHiddenFiles
                                         errorHandler:nil];
    NSMutableArray<NSString *> *paths = [NSMutableArray array];
    for (NSURL *url in walk) {
      if ([playableExtensions() containsObject:url.pathExtension.lowercaseString]) {
        [paths addObject:url.path];
      }
    }
    [paths sortUsingSelector:@selector(compare:)];
    for (NSString *path in paths) {
      @autoreleasepool {
        std::string record = recordOf(path);
        if (!record.empty()) {
          post(PS_UI_EVENT_MEDIA_FOUND, handle, 0, std::move(record));
          ++found;
        }
      }
    }
    post(PS_UI_EVENT_MEDIA_DONE, handle, found, std::string());
  });
  return handle;
}

bool ps_ui_http_set_timeout(double seconds) {
  requireOwnerThread("ps_ui_http_set_timeout");
  if (!usable() || !(seconds >= 1) || !(seconds <= 300)) {
    return false;
  }
  requestTimeout() = seconds;
  return true;
}

uint64_t ps_ui_http_get(const char *url, const char *headers) {
  requireOwnerThread("ps_ui_http_get");
  NSMutableURLRequest *request = usable() && url != nullptr ? requestOf(url, headers) : nil;
  return request != nil ? startRequest(request) : 0;
}

uint64_t ps_ui_http_post(const char *url, const char *headers, const char *body) {
  requireOwnerThread("ps_ui_http_post");
  NSMutableURLRequest *request = usable() && url != nullptr ? requestOf(url, headers) : nil;
  if (request == nil) {
    return 0;
  }
  request.HTTPMethod = @"POST";
  request.HTTPBody = [toNSString(body) dataUsingEncoding:NSUTF8StringEncoding];
  return startRequest(request);
}

uint64_t ps_ui_http_put(const char *url, const char *headers, const char *body) {
  requireOwnerThread("ps_ui_http_put");
  NSMutableURLRequest *request = usable() && url != nullptr ? requestOf(url, headers) : nil;
  if (request == nil) {
    return 0;
  }
  request.HTTPMethod = @"PUT";
  request.HTTPBody = [toNSString(body) dataUsingEncoding:NSUTF8StringEncoding];
  return startRequest(request);
}

const char *ps_ui_new_uuid(void) {
  requireOwnerThread("ps_ui_new_uuid");
  State &s = state();
  s.returnedText.clear();
  if (usable()) {
    s.returnedText = NSUUID.UUID.UUIDString.lowercaseString.UTF8String;
  }
  return s.returnedText.c_str();
}

uint64_t ps_ui_http_download(const char *url, const char *headers, const char *path) {
  requireOwnerThread("ps_ui_http_download");
  NSMutableURLRequest *request = usable() && url != nullptr ? requestOf(url, headers) : nil;
  if (request == nil || path == nullptr || *path == '\0') {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  NSString *target = toNSString(path);
  const std::string targetText = path;
  NSURLSessionDownloadTask *task = [NSURLSession.sharedSession
      downloadTaskWithRequest:request
            completionHandler:^(NSURL *location, NSURLResponse *response, NSError *error) {
              int32_t status = statusOf(response, error);
              if (status >= 200 && status < 300 && location != nil) {
                NSFileManager *files = NSFileManager.defaultManager;
                [files createDirectoryAtPath:target.stringByDeletingLastPathComponent
                    withIntermediateDirectories:YES
                                     attributes:nil
                                          error:nil];
                [files removeItemAtPath:target error:nil];
                if (![files moveItemAtURL:location toURL:[NSURL fileURLWithPath:target] error:nil]) {
                  status = 0;
                }
              }
              post(PS_UI_EVENT_HTTP, handle, status, targetText);
            }];
  [task resume];
  return handle;
}

} // extern "C"
