#include "drive_sound.h"

#include <SDL.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include "cap32.h"
#include "disk.h"
#include "log.h"

extern t_CPC CPC;
extern t_FDC FDC;
extern t_drive driveA;
extern t_drive driveB;
extern "C" {
extern const int16_t PrinterSound_Data[];
extern const unsigned PrinterSound_Samples;
}

namespace {

constexpr int RATE = 16000;   // same as the printer recording
constexpr int STEP_GAP = RATE * 7 / 1000;       // 7 ms between two head steps
constexpr Uint32 IDLE_MS = 400;

SDL_AudioDeviceID device = 0;
bool openFailed = false;
bool playing = false;
Uint32 lastActive = 0;
std::atomic<bool> motor{false};
std::atomic<int> pendingSteps{0};
std::atomic<int> volume{80};
std::atomic<bool> printerOn{false};
unsigned printerPos = 0;

// synthesis state (audio thread only)
unsigned long long sampleCount = 0;
float lowNoise = 0.f, lowNoise2 = 0.f;
int clickPos = -1;       // position inside the current click, -1 = none
int gapCounter = 0;
uint32_t rng = 12345;

float noise()
{
  rng = rng * 1664525u + 1013904223u;
  return static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.f;
}

void SDLCALL callback(void*, Uint8* stream, int len)
{
  int16_t* out = reinterpret_cast<int16_t*>(stream);
  const int samples = len / 2;
  const bool m = motor.load();
  const float vol = volume.load() / 100.f;
  for (int i = 0; i < samples; ++i) {
    float v = 0.f;
    if (m) {
      // spindle: low rumble plus a quiet bearing hum
      lowNoise += 0.04f * (noise() - lowNoise);
      lowNoise2 += 0.3f * (noise() - lowNoise2);
      const float t = static_cast<float>(sampleCount) / RATE;
      v += 0.55f * lowNoise + 0.05f * lowNoise2 + 0.06f * std::sin(6.2831853f * 96.f * t) + 0.03f * std::sin(6.2831853f * 192.f * t);
    }
    // head step: short thump with a click
    if (clickPos < 0 && gapCounter <= 0 && pendingSteps.load() > 0) {
      pendingSteps.fetch_sub(1);
      clickPos = 0;
      gapCounter = STEP_GAP;
    }
    if (gapCounter > 0) --gapCounter;
    if (clickPos >= 0) {
      const float t = static_cast<float>(clickPos) / RATE;
      const float env = std::exp(-t / 0.0022f);
      v += 1.8f * env * (0.6f * noise() + 0.8f * std::sin(6.2831853f * 140.f * t));
      if (++clickPos > RATE / 40) clickPos = -1;
    }
    ++sampleCount;
    float s = v * 5000.f * vol;
    if (printerOn.load()) {
      s += PrinterSound_Data[printerPos];
      if (++printerPos >= PrinterSound_Samples) printerPos = 0;
    }
    if (s > 32000.f) s = 32000.f;
    if (s < -32000.f) s = -32000.f;
    out[i] = static_cast<int16_t>(s);
  }
}

bool Open()
{
  if (device != 0) return true;
  if (openFailed) return false;
  SDL_AudioSpec want{}, have{};
  want.freq = RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  want.callback = callback;
  device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (device == 0) {
    LOG_ERROR("Drive sound: could not open audio: " << SDL_GetError());
    openFailed = true;
    return false;
  }
  return true;
}

void stop()
{
  if (playing && device != 0) SDL_PauseAudioDevice(device, 1);
  playing = false;
}

} // namespace

void drive_sound_update()
{
  static unsigned prevA = 0, prevB = 0;
  const bool on = CPC.drive_sound != 0;
  const Uint32 now = SDL_GetTicks();
  const bool motorOn = on && FDC.motor && (driveA.tracks != 0 || driveB.tracks != 0);
  motor.store(motorOn);
  volume.store(static_cast<int>(CPC.snd_volume));
  int steps = 0;
  if (on) {
    unsigned a = driveA.current_track, b = driveB.current_track;
    steps += static_cast<int>(a > prevA ? a - prevA : prevA - a);
    steps += static_cast<int>(b > prevB ? b - prevB : prevB - b);
  }
  prevA = driveA.current_track;
  prevB = driveB.current_track;
  if (steps > 12) steps = 12;
  if (steps > 0) pendingSteps.fetch_add(steps);
  if (motorOn || pendingSteps.load() > 0 || printerOn.load()) {
    lastActive = now;
    if (!playing && Open()) {
      SDL_PauseAudioDevice(device, 0);
      playing = true;
    }
  } else if (playing && now - lastActive > IDLE_MS) {
    stop();
  }
}

void effects_set_printer(bool on)
{
  printerOn.store(on);
}

void drive_sound_shutdown()
{
  stop();
  if (device != 0) {
    SDL_CloseAudioDevice(device);
    device = 0;
  }
}
