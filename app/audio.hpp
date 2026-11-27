// Turns the bench's recorded sound into what comes out of the speakers.
// The simulation produces one sample per step on the main thread; the audio
// device asks for samples on its own thread. A ring buffer sits between them.
#pragma once

#include <cstddef>
#include <vector>

#include <raylib.h>

class AudioOut {
 public:
  static constexpr int kSampleRate = 10000;  // one sample per 0.1 ms simulation step

  // Opens the sound device. Without this (a muted run, or no device) feed() still works but nothing is heard.
  bool start();
  void stop();
  bool playing() const { return started_; }

  // Takes the samples the bench recorded since last time (and empties the vector).
  void feed(std::vector<float>& samples);

  bool muted = false;
  float volume = 0.25f;
  // How loud the last batch was, 0..1: lets the scene show that something is sounding.
  float level() const { return level_; }

  // The device side: fills `out` with the next `frames` samples, silence when there are none.
  // Public so it can be exercised without a sound device.
  static void pull(float* out, unsigned frames);

 private:
  bool started_ = false;
  AudioStream stream_{};
  float level_ = 0.0f;
  float previousIn_ = 0.0f, previousOut_ = 0.0f;  // for removing the steady (DC) part of the signal
};
