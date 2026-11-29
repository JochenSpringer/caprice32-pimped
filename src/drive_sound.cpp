#include "drive_sound.h"

#include <SDL.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include "cap32.h"
#include "disk.h"
#include "drive_sound_data.h"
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

constexpr int RATE = 22050;   // rate of the WinAPE drive recordings
constexpr int PRINTER_RATE = 16000;
constexpr int MOTOR_LEN = sizeof(DriveMotor_Data) / sizeof(DriveMotor_Data[0]);
constexpr int SEEK_LEN = sizeof(DriveSeek_Data) / sizeof(DriveSeek_Data[0]);
constexpr Uint32 IDLE_MS = 400;
constexpr Uint32 ACCESS_MS = 120;   // the drive sounds end this long after the last disc access
constexpr float GAIN = 0.45f;       // the recordings are loud

SDL_AudioDeviceID device = 0;
bool openFailed = false;
bool playing = false;
Uint32 lastActive = 0;
std::atomic<bool> motor{false};
std::atomic<int> pendingSteps{0};
std::atomic<int> volume{80};
std::atomic<bool> printerOn{false};

// playback state (audio thread only)
int motorPos = 0;
int seekPos = -1;        // position inside the seek sound, -1 = none
double printerPos = 0.0;

void SDLCALL callback(void*, Uint8* stream, int len)
{
  int16_t* out = reinterpret_cast<int16_t*>(stream);
  const int samples = len / 2;
  const bool m = motor.load();
  const float vol = volume.load() / 100.f * GAIN;
  for (int i = 0; i < samples; ++i) {
    float s = 0.f;
    if (m) {
      s += DriveMotor_Data[motorPos];
      if (++motorPos >= MOTOR_LEN) motorPos = 0;
    }
    // head movement: the recorded seek noise once per movement
    if (seekPos < 0 && pendingSteps.load() > 0) {
      pendingSteps.store(0);
      seekPos = 0;
    }
    if (seekPos >= 0) {
      s += DriveSeek_Data[seekPos];
      if (++seekPos >= SEEK_LEN) seekPos = -1;
    }
    s *= vol;
    if (printerOn.load()) {
      s += PrinterSound_Data[static_cast<unsigned>(printerPos)];
      printerPos += static_cast<double>(PRINTER_RATE) / RATE;
      if (printerPos >= PrinterSound_Samples) printerPos = 0.0;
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
  static Uint32 lastAccess = 0;
  const bool busy = FDC.phase != CMD_PHASE;   // the controller is executing a command: the disc is being accessed
  volume.store(static_cast<int>(CPC.snd_volume));
  int steps = 0;
  if (on) {
    unsigned a = driveA.current_track, b = driveB.current_track;
    steps += static_cast<int>(a > prevA ? a - prevA : prevA - a);
    steps += static_cast<int>(b > prevB ? b - prevB : prevB - b);
  }
  prevA = driveA.current_track;
  prevB = driveB.current_track;
  if (busy || steps > 0) lastAccess = now;
  const bool motorOn = on && FDC.motor && (driveA.tracks != 0 || driveB.tracks != 0) && now - lastAccess < ACCESS_MS;
  motor.store(motorOn);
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
