#pragma once

/* The audio, media and HTTP calls of the PrimeStruct native UI C ABI (NativeUi.h): include <primec/ui/NativeUi.h>, which includes this file inside its
 * extern "C" block, and see the lifetime note and the versioning rules there. */

#include <stdbool.h>
#include <stdint.h>

/* Audio (PS_UI_FEATURE_AUDIO) ------------------------------------------------- */

/* The states of a player. */
enum {
  PS_UI_AUDIO_IDLE = 0,
  PS_UI_AUDIO_LOADING = 1,
  PS_UI_AUDIO_PLAYING = 2,
  PS_UI_AUDIO_PAUSED = 3,
  PS_UI_AUDIO_ENDED = 4,
  PS_UI_AUDIO_FAILED = 5
};

/* A player of one track at a time. */
uint64_t ps_ui_audio_create(void);
/* Loads a file path or an http(s) URL and starts playing it when it is ready. */
bool ps_ui_audio_open(uint64_t player, const char *location);
bool ps_ui_audio_play(uint64_t player);
bool ps_ui_audio_pause(uint64_t player);
/* Stops and goes back to the start of the track. */
bool ps_ui_audio_stop(uint64_t player);
bool ps_ui_audio_seek(uint64_t player, double seconds);
/* 0 to 1. */
bool ps_ui_audio_set_volume(uint64_t player, double volume);
int32_t ps_ui_audio_state(uint64_t player);
double ps_ui_audio_position(uint64_t player);
/* The length of the track in seconds; 0 while unknown. */
double ps_ui_audio_duration(uint64_t player);
/* The loudness of band `band` of `bands` (log-spaced, low to high) in what plays now, 0 to 1. */
double ps_ui_audio_level(uint64_t player, int32_t band, int32_t bands);
/* Sample `index` of the last `count` samples that played (mono), -1 to 1, for an oscilloscope. */
double ps_ui_audio_sample(uint64_t player, int32_t index, int32_t count);

/* Starts reading the loudness of a whole file (path or URL) in `buckets` parts, in the background; the program gets
 * PS_UI_EVENT_WAVEFORM. Returns the waveform. */
uint64_t ps_ui_waveform_create(const char *location, int32_t buckets);
/* The peak of part `index`, 0 to 1 (0 before the event or after a failure). */
double ps_ui_waveform_value(uint64_t waveform, int32_t index);
bool ps_ui_waveform_free(uint64_t waveform);

/* A file's tags as one record of fields separated by 0x1F: path, title, artist, album, album artist, year, genre,
 * track number, track count, disc number, duration in seconds, format ("FLAC"), sample rate in Hz, bitrate in
 * kbit/s. A missing tag is "". "" for a file that is not playable audio. See the lifetime note above. */
const char *ps_ui_media_tags(const char *path);
/* Writes the picture embedded in the file `path` to `imagePath`. False when it has none. */
bool ps_ui_media_artwork(const char *path, const char *imagePath);
/* Walks `folder` and its subfolders for playable files in the background, sending PS_UI_EVENT_MEDIA_FOUND for each
 * (with its record) and PS_UI_EVENT_MEDIA_DONE at the end. Returns the scan, or 0 for a folder that is missing. */
uint64_t ps_ui_media_scan(const char *folder);

/* HTTP (PS_UI_FEATURE_HTTP) ---------------------------------------------------- */

/* Starts a GET of `url` with `headers` ("Name: value" lines separated by '\n', "" for none); the program gets
 * PS_UI_EVENT_HTTP with the body. Returns the request, or 0 for a URL that is not http or https. */
uint64_t ps_ui_http_get(const char *url, const char *headers);
/* The same, writing the body to the file `path` (made with its folder), for images. */
uint64_t ps_ui_http_download(const char *url, const char *headers, const char *path);
/* Starts a POST of `body` ("" for none) to `url` with `headers`, as ps_ui_http_get: the answer's body comes with
 * PS_UI_EVENT_HTTP. A body's type is the program's to name with a Content-Type header. */
uint64_t ps_ui_http_post(const char *url, const char *headers, const char *body);
/* The same as a PUT, for a service that takes a change that way. */
uint64_t ps_ui_http_put(const char *url, const char *headers, const char *body);
/* How long the requests started after this call wait for the server before they end with status 0: `seconds`,
 * between 1 and 300 (30 until it is called). False for a value outside that range. */
bool ps_ui_http_set_timeout(double seconds);
