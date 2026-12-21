// Players and waveforms of the AppKit backend (PS_UI_FEATURE_AUDIO, NativeUi.h).
//
// A player is an AVPlayer, so files and http(s) streams play the same way. What plays passes through an
// MTAudioProcessingTap that copies it, as mono samples, into a ring the main thread reads: ps_ui_audio_level runs an FFT
// over the newest 2048 samples (vDSP) and ps_ui_audio_sample hands them out for an oscilloscope. A waveform reads a
// local file with AVAssetReader on a background queue.

#include "NativeUiAppKitState.h"

#import <AVFoundation/AVFoundation.h>
#import <Accelerate/Accelerate.h>
#import <MediaToolbox/MediaToolbox.h>
#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace primec::ui::appkit::detail;

namespace {

constexpr size_t RingSize = 8192; // a power of two
constexpr int FftLog2 = 11;
constexpr size_t FftSize = size_t{1} << FftLog2;

// The newest samples that played, written by the tap's thread and read by the main thread. A torn read shows a
// frame of slightly mixed samples, which an analyser cannot tell from music.
struct SampleRing {
  std::array<float, RingSize> samples{};
  std::atomic<uint64_t> written{0};
  std::atomic<double> sampleRate{44100};
};

struct TapContext {
  std::shared_ptr<SampleRing> ring;
  bool nonInterleaved = true;
  bool isFloat = true;
  UInt32 channels = 2;
};

void tapInit(MTAudioProcessingTapRef tap, void *clientInfo, void **tapStorageOut) {
  (void)tap;
  *tapStorageOut = clientInfo;
}

void tapFinalize(MTAudioProcessingTapRef tap) {
  delete static_cast<TapContext *>(MTAudioProcessingTapGetStorage(tap));
}

void tapPrepare(MTAudioProcessingTapRef tap, CMItemCount maxFrames, const AudioStreamBasicDescription *format) {
  (void)maxFrames;
  auto *context = static_cast<TapContext *>(MTAudioProcessingTapGetStorage(tap));
  context->nonInterleaved = (format->mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
  context->isFloat = (format->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
  context->channels = std::max<UInt32>(1, format->mChannelsPerFrame);
  context->ring->sampleRate.store(format->mSampleRate);
}

void tapUnprepare(MTAudioProcessingTapRef tap) { (void)tap; }

void tapProcess(MTAudioProcessingTapRef tap, CMItemCount frames, MTAudioProcessingTapFlags flags,
                AudioBufferList *buffers, CMItemCount *framesOut, MTAudioProcessingTapFlags *flagsOut) {
  (void)flags;
  if (MTAudioProcessingTapGetSourceAudio(tap, frames, buffers, flagsOut, nullptr, framesOut) != noErr) {
    return;
  }
  auto *context = static_cast<TapContext *>(MTAudioProcessingTapGetStorage(tap));
  if (!context->isFloat || buffers->mNumberBuffers == 0) {
    return;
  }
  SampleRing &ring = *context->ring;
  uint64_t at = ring.written.load(std::memory_order_relaxed);
  const CMItemCount count = *framesOut;
  for (CMItemCount i = 0; i < count; ++i) {
    float sum = 0;
    if (context->nonInterleaved) {
      const UInt32 used = std::min<UInt32>(buffers->mNumberBuffers, 2);
      for (UInt32 b = 0; b < used; ++b) {
        sum += static_cast<const float *>(buffers->mBuffers[b].mData)[i];
      }
      sum /= used;
    } else {
      const auto *data = static_cast<const float *>(buffers->mBuffers[0].mData);
      const UInt32 used = std::min<UInt32>(context->channels, 2);
      for (UInt32 c = 0; c < used; ++c) {
        sum += data[i * context->channels + c];
      }
      sum /= used;
    }
    ring.samples[at % RingSize] = sum;
    ++at;
  }
  ring.written.store(at, std::memory_order_release);
}

} // namespace

@interface PSAudioPlayer : NSObject
@property(nonatomic) uint64_t handle;
@property(nonatomic, strong) AVPlayer *player;
@property(nonatomic, strong) AVPlayerItem *item;
@property(nonatomic) int32_t state;
@property(nonatomic) float volume;
@end

namespace {

struct PlayerRecord {
  PSAudioPlayer *object = nil;
  std::shared_ptr<SampleRing> ring = std::make_shared<SampleRing>();
  std::vector<double> levels; // the smoothed levels of the last analysis
  int32_t levelBands = 0;
  double analysedAt = -1;
};

struct WaveformRecord {
  std::vector<double> values;
};

struct AudioWorld {
  std::unordered_map<uint64_t, PlayerRecord> players;
  std::unordered_map<uint64_t, WaveformRecord> waveforms;
  FFTSetup fft = nullptr;
  std::vector<float> window;
};

AudioWorld &world() {
  static AudioWorld instance;
  return instance;
}

PlayerRecord *playerRecord(uint64_t handle) {
  if (!usable()) {
    return nullptr;
  }
  auto it = world().players.find(handle);
  return it != world().players.end() ? &it->second : nullptr;
}

void announce(PSAudioPlayer *player, int32_t next) {
  if (player.state == next) {
    return;
  }
  player.state = next;
  PendingEvent event;
  event.kind = PS_UI_EVENT_AUDIO;
  event.widget = player.handle;
  event.command = next;
  state().pending.push_back(event);
  wakeEventLoop();
}

// Puts the tap on the item's first audio track once its tracks are known.
void attachTap(AVPlayerItem *item, const std::shared_ptr<SampleRing> &ring) {
  AVAsset *asset = item.asset;
  [asset loadValuesAsynchronouslyForKeys:@[ @"tracks" ]
                       completionHandler:^{
                         dispatch_async(dispatch_get_main_queue(), ^{
                           NSArray<AVAssetTrack *> *tracks = [asset tracksWithMediaType:AVMediaTypeAudio];
                           if (tracks.count == 0) {
                             return;
                           }
                           MTAudioProcessingTapCallbacks callbacks;
                           callbacks.version = kMTAudioProcessingTapCallbacksVersion_0;
                           callbacks.clientInfo = new TapContext{ring};
                           callbacks.init = tapInit;
                           callbacks.finalize = tapFinalize;
                           callbacks.prepare = tapPrepare;
                           callbacks.unprepare = tapUnprepare;
                           callbacks.process = tapProcess;
                           MTAudioProcessingTapRef tap = nullptr;
                           if (MTAudioProcessingTapCreate(kCFAllocatorDefault, &callbacks,
                                                          kMTAudioProcessingTapCreationFlag_PostEffects,
                                                          &tap) != noErr) {
                             delete static_cast<TapContext *>(callbacks.clientInfo);
                             return;
                           }
                           AVMutableAudioMixInputParameters *parameters =
                               [AVMutableAudioMixInputParameters audioMixInputParametersWithTrack:tracks.firstObject];
                           parameters.audioTapProcessor = tap;
                           CFRelease(tap);
                           AVMutableAudioMix *mix = [AVMutableAudioMix audioMix];
                           mix.inputParameters = @[ parameters ];
                           item.audioMix = mix;
                         });
                       }];
}

NSURL *urlOf(const char *location) {
  NSString *text = toNSString(location);
  if ([text hasPrefix:@"http://"] || [text hasPrefix:@"https://"] || [text hasPrefix:@"file://"]) {
    return [NSURL URLWithString:text];
  }
  return [NSURL fileURLWithPath:text];
}

// Analyses the newest samples into `bands` log-spaced bands from 40 Hz to 16 kHz, with a fall of about 12 dB a frame.
void analyse(PlayerRecord &record, int32_t bands) {
  AudioWorld &w = world();
  if (w.fft == nullptr) {
    w.fft = vDSP_create_fftsetup(FftLog2, kFFTRadix2);
    w.window.resize(FftSize);
    vDSP_hann_window(w.window.data(), FftSize, vDSP_HANN_NORM);
  }
  const SampleRing &ring = *record.ring;
  const uint64_t written = ring.written.load(std::memory_order_acquire);
  std::vector<float> samples(FftSize, 0.0f);
  for (size_t i = 0; i < FftSize && written >= FftSize; ++i) {
    samples[i] = ring.samples[(written - FftSize + i) % RingSize] * w.window[i];
  }
  std::vector<float> real(FftSize / 2), imaginary(FftSize / 2);
  DSPSplitComplex split{real.data(), imaginary.data()};
  vDSP_ctoz(reinterpret_cast<const DSPComplex *>(samples.data()), 2, &split, 1, FftSize / 2);
  vDSP_fft_zrip(w.fft, &split, 1, FftLog2, FFT_FORWARD);
  std::vector<float> magnitudes(FftSize / 2);
  vDSP_zvabs(&split, 1, magnitudes.data(), 1, FftSize / 2);
  const double rate = ring.sampleRate.load();
  const double binHz = rate / FftSize;
  if (record.levelBands != bands) {
    record.levels.assign(static_cast<size_t>(bands), 0.0);
    record.levelBands = bands;
  }
  const bool playing = record.object.state == PS_UI_AUDIO_PLAYING;
  for (int32_t band = 0; band < bands; ++band) {
    const double low = 40.0 * std::pow(400.0, static_cast<double>(band) / bands);
    const double high = 40.0 * std::pow(400.0, static_cast<double>(band + 1) / bands);
    size_t from = static_cast<size_t>(low / binHz);
    size_t to = std::max(from + 1, static_cast<size_t>(high / binHz));
    to = std::min(to, magnitudes.size());
    float peak = 0;
    for (size_t bin = from; bin < to; ++bin) {
      peak = std::max(peak, magnitudes[bin]);
    }
    const double db = 20.0 * std::log10(std::max(1e-9, peak / (FftSize / 4.0)));
    const double level = playing ? std::clamp((db + 72.0) / 66.0, 0.0, 1.0) : 0.0;
    double &shown = record.levels[static_cast<size_t>(band)];
    shown = std::max(level, shown * 0.78);
  }
}

} // namespace

@implementation PSAudioPlayer

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context {
  if ([keyPath isEqualToString:@"status"] && object == self.item) {
    if (self.item.status == AVPlayerItemStatusFailed) {
      announce(self, PS_UI_AUDIO_FAILED);
    }
    return;
  }
  if ([keyPath isEqualToString:@"timeControlStatus"] && object == self.player) {
    switch (self.player.timeControlStatus) {
    case AVPlayerTimeControlStatusPlaying:
      announce(self, PS_UI_AUDIO_PLAYING);
      break;
    case AVPlayerTimeControlStatusWaitingToPlayAtSpecifiedRate:
      if (self.state != PS_UI_AUDIO_PLAYING) {
        announce(self, PS_UI_AUDIO_LOADING);
      }
      break;
    case AVPlayerTimeControlStatusPaused:
      if (self.state == PS_UI_AUDIO_PLAYING || self.state == PS_UI_AUDIO_LOADING) {
        announce(self, PS_UI_AUDIO_PAUSED);
      }
      break;
    }
  }
}

- (void)ended:(NSNotification *)note {
  if (note.object == self.item) {
    announce(self, PS_UI_AUDIO_ENDED);
  }
}

- (void)failed:(NSNotification *)note {
  if (note.object == self.item) {
    announce(self, PS_UI_AUDIO_FAILED);
  }
}

- (void)forgetItem {
  if (self.item != nil) {
    [self.item removeObserver:self forKeyPath:@"status"];
    [NSNotificationCenter.defaultCenter removeObserver:self name:nil object:self.item];
    self.item = nil;
  }
}

- (void)dealloc {
  [self forgetItem];
  if (self.player != nil) {
    [self.player removeObserver:self forKeyPath:@"timeControlStatus"];
  }
}

@end

extern "C" {

uint64_t ps_ui_audio_create(void) {
  requireOwnerThread("ps_ui_audio_create");
  if (!usable()) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  PSAudioPlayer *object = [[PSAudioPlayer alloc] init];
  object.handle = handle;
  object.player = [[AVPlayer alloc] init];
  object.player.automaticallyWaitsToMinimizeStalling = YES;
  object.volume = 1;
  [object.player addObserver:object forKeyPath:@"timeControlStatus" options:0 context:nullptr];
  PlayerRecord record;
  record.object = object;
  world().players[handle] = record;
  return handle;
}

bool ps_ui_audio_open(uint64_t handle, const char *location) {
  requireOwnerThread("ps_ui_audio_open");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || location == nullptr || *location == '\0') {
    return false;
  }
  PSAudioPlayer *object = record->object;
  [object forgetItem];
  record->ring = std::make_shared<SampleRing>();
  record->levels.clear();
  record->levelBands = 0;
  AVPlayerItem *item = [AVPlayerItem playerItemWithURL:urlOf(location)];
  object.item = item;
  [item addObserver:object forKeyPath:@"status" options:0 context:nullptr];
  [NSNotificationCenter.defaultCenter addObserver:object
                                         selector:@selector(ended:)
                                             name:AVPlayerItemDidPlayToEndTimeNotification
                                           object:item];
  [NSNotificationCenter.defaultCenter addObserver:object
                                         selector:@selector(failed:)
                                             name:AVPlayerItemFailedToPlayToEndTimeNotification
                                           object:item];
  attachTap(item, record->ring);
  [object.player replaceCurrentItemWithPlayerItem:item];
  object.player.volume = object.volume;
  object.state = PS_UI_AUDIO_IDLE;
  announce(object, PS_UI_AUDIO_LOADING);
  [object.player play];
  return true;
}

bool ps_ui_audio_play(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_play");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || record->object.item == nil || record->object.state == PS_UI_AUDIO_FAILED) {
    return false;
  }
  if (record->object.state == PS_UI_AUDIO_ENDED) {
    [record->object.player seekToTime:kCMTimeZero];
  }
  [record->object.player play];
  return true;
}

bool ps_ui_audio_pause(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_pause");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || record->object.item == nil) {
    return false;
  }
  [record->object.player pause];
  announce(record->object, PS_UI_AUDIO_PAUSED);
  return true;
}

bool ps_ui_audio_stop(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_stop");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr) {
    return false;
  }
  [record->object.player pause];
  [record->object.player seekToTime:kCMTimeZero];
  announce(record->object, record->object.item != nil ? PS_UI_AUDIO_PAUSED : PS_UI_AUDIO_IDLE);
  return true;
}

bool ps_ui_audio_seek(uint64_t handle, double seconds) {
  requireOwnerThread("ps_ui_audio_seek");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || record->object.item == nil || std::isnan(seconds)) {
    return false;
  }
  [record->object.player seekToTime:CMTimeMakeWithSeconds(std::max(0.0, seconds), 600)
                    toleranceBefore:kCMTimeZero
                     toleranceAfter:kCMTimeZero];
  return true;
}

bool ps_ui_audio_set_volume(uint64_t handle, double volume) {
  requireOwnerThread("ps_ui_audio_set_volume");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || std::isnan(volume)) {
    return false;
  }
  record->object.volume = static_cast<float>(std::clamp(volume, 0.0, 1.0));
  record->object.player.volume = record->object.volume;
  return true;
}

int32_t ps_ui_audio_state(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_state");
  PlayerRecord *record = playerRecord(handle);
  return record != nullptr ? record->object.state : PS_UI_AUDIO_IDLE;
}

double ps_ui_audio_position(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_position");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || record->object.item == nil) {
    return 0;
  }
  const double seconds = CMTimeGetSeconds(record->object.player.currentTime);
  return std::isfinite(seconds) ? std::max(0.0, seconds) : 0;
}

double ps_ui_audio_duration(uint64_t handle) {
  requireOwnerThread("ps_ui_audio_duration");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || record->object.item == nil) {
    return 0;
  }
  const double seconds = CMTimeGetSeconds(record->object.item.duration);
  return std::isfinite(seconds) ? std::max(0.0, seconds) : 0;
}

double ps_ui_audio_level(uint64_t handle, int32_t band, int32_t bands) {
  requireOwnerThread("ps_ui_audio_level");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || bands < 1 || bands > 512 || band < 0 || band >= bands) {
    return 0;
  }
  // One analysis serves every band a frame asks for.
  const double now = CACurrentMediaTime();
  if (record->levelBands != bands || now - record->analysedAt > 0.012) {
    analyse(*record, bands);
    record->analysedAt = now;
  }
  return record->levels[static_cast<size_t>(band)];
}

double ps_ui_audio_sample(uint64_t handle, int32_t index, int32_t count) {
  requireOwnerThread("ps_ui_audio_sample");
  PlayerRecord *record = playerRecord(handle);
  if (record == nullptr || count < 1 || count > static_cast<int32_t>(RingSize) || index < 0 || index >= count ||
      record->object.state != PS_UI_AUDIO_PLAYING) {
    return 0;
  }
  const SampleRing &ring = *record->ring;
  const uint64_t written = ring.written.load(std::memory_order_acquire);
  if (written < static_cast<uint64_t>(count)) {
    return 0;
  }
  return std::clamp(static_cast<double>(ring.samples[(written - count + index) % RingSize]), -1.0, 1.0);
}

uint64_t ps_ui_waveform_create(const char *location, int32_t buckets) {
  requireOwnerThread("ps_ui_waveform_create");
  if (!usable() || location == nullptr || *location == '\0' || buckets < 1 || buckets > 100000) {
    return 0;
  }
  const uint64_t handle = state().nextHandle++;
  world().waveforms[handle] = WaveformRecord{};
  NSURL *url = urlOf(location);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    std::vector<double> peaks(static_cast<size_t>(buckets), 0.0);
    bool ok = false;
    @autoreleasepool {
      if (url.isFileURL) {
        AVURLAsset *asset = [AVURLAsset URLAssetWithURL:url options:nil];
        AVAssetTrack *track = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        NSError *error = nil;
        AVAssetReader *reader = track != nil ? [AVAssetReader assetReaderWithAsset:asset error:&error] : nil;
        if (reader != nil) {
          NSDictionary *settings = @{
            AVFormatIDKey : @(kAudioFormatLinearPCM),
            AVLinearPCMBitDepthKey : @16,
            AVLinearPCMIsFloatKey : @NO,
            AVLinearPCMIsBigEndianKey : @NO,
            AVLinearPCMIsNonInterleaved : @NO,
            AVNumberOfChannelsKey : @1,
            AVSampleRateKey : @11025
          };
          AVAssetReaderTrackOutput *output = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track
                                                                                        outputSettings:settings];
          [reader addOutput:output];
          const double total = std::max(1.0, CMTimeGetSeconds(asset.duration) * 11025.0);
          uint64_t frame = 0;
          if ([reader startReading]) {
            while (CMSampleBufferRef buffer = [output copyNextSampleBuffer]) {
              CMBlockBufferRef block = CMSampleBufferGetDataBuffer(buffer);
              size_t length = 0;
              char *data = nullptr;
              if (block != nullptr &&
                  CMBlockBufferGetDataPointer(block, 0, nullptr, &length, &data) == kCMBlockBufferNoErr) {
                const auto *samples = reinterpret_cast<const int16_t *>(data);
                const size_t count = length / sizeof(int16_t);
                for (size_t i = 0; i < count; ++i, ++frame) {
                  const size_t bucket =
                      std::min(peaks.size() - 1, static_cast<size_t>(frame / total * static_cast<double>(buckets)));
                  peaks[bucket] = std::max(peaks[bucket], std::abs(samples[i]) / 32768.0);
                }
              }
              CFRelease(buffer);
            }
            ok = reader.status == AVAssetReaderStatusCompleted;
          }
        }
      }
    }
    if (ok) {
      // Loudness looks right to the eye on a square-root scale.
      for (double &peak : peaks) {
        peak = std::sqrt(peak);
      }
    }
    dispatch_async(dispatch_get_main_queue(), ^{
      auto it = world().waveforms.find(handle);
      if (it == world().waveforms.end()) {
        return;
      }
      if (ok) {
        it->second.values = peaks;
      }
      PendingEvent event;
      event.kind = PS_UI_EVENT_WAVEFORM;
      event.widget = handle;
      event.command = ok ? 1 : 0;
      state().pending.push_back(event);
      wakeEventLoop();
    });
  });
  return handle;
}

double ps_ui_waveform_value(uint64_t waveform, int32_t index) {
  requireOwnerThread("ps_ui_waveform_value");
  if (!usable()) {
    return 0;
  }
  auto it = world().waveforms.find(waveform);
  if (it == world().waveforms.end() || index < 0 || index >= static_cast<int32_t>(it->second.values.size())) {
    return 0;
  }
  return it->second.values[static_cast<size_t>(index)];
}

bool ps_ui_waveform_free(uint64_t waveform) {
  requireOwnerThread("ps_ui_waveform_free");
  return usable() && world().waveforms.erase(waveform) > 0;
}

} // extern "C"
