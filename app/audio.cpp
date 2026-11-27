#include "audio.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace {

// One writer (the main thread) and one reader (the audio thread): each owns one index.
constexpr unsigned kRingSize = 16384;  // a power of two
float ring[kRingSize];
std::atomic<unsigned> writeAt{0}, readAt{0};
float lastOut = 0.0f;  // audio thread only

constexpr unsigned kMaxQueued = 2500;  // a quarter second: beyond this, new sound is dropped rather than heard late

void callback(void* buffer, unsigned frames) { AudioOut::pull(static_cast<float*>(buffer), frames); }

}  // namespace

void AudioOut::pull(float* out, unsigned frames) {
  unsigned r = readAt.load(std::memory_order_relaxed);
  const unsigned w = writeAt.load(std::memory_order_acquire);
  for (unsigned i = 0; i < frames; ++i) {
    if (r != w) lastOut = ring[r++ % kRingSize];
    else lastOut *= 0.98f;  // ran dry: fade out instead of clicking
    out[i] = lastOut;
  }
  readAt.store(r, std::memory_order_release);
}

bool AudioOut::start() {
  InitAudioDevice();
  if (!IsAudioDeviceReady()) return false;
  SetAudioStreamBufferSizeDefault(512);
  stream_ = LoadAudioStream(kSampleRate, 32, 1);  // 32-bit float, mono
  SetAudioStreamCallback(stream_, callback);
  PlayAudioStream(stream_);
  started_ = true;
  return true;
}

void AudioOut::stop() {
  if (!started_) return;
  StopAudioStream(stream_);
  UnloadAudioStream(stream_);
  CloseAudioDevice();
  started_ = false;
}

void AudioOut::feed(std::vector<float>& samples) {
  unsigned w = writeAt.load(std::memory_order_relaxed);
  const unsigned queued = w - readAt.load(std::memory_order_acquire);
  const bool room = queued + samples.size() < kMaxQueued;
  float peak = 0.0f;
  for (float in : samples) {
    // A speaker driven from 0 to 9 V sits at 4.5 V on average; only the changes are sound.
    const float out = in - previousIn_ + 0.995f * previousOut_;
    previousIn_ = in;
    previousOut_ = out;
    peak = std::max(peak, std::fabs(out));
    if (room) ring[w++ % kRingSize] = muted ? 0.0f : std::clamp(out * volume, -1.0f, 1.0f);
  }
  if (samples.empty()) previousOut_ *= 0.9f;
  writeAt.store(w, std::memory_order_release);
  level_ = samples.empty() ? level_ * 0.8f : std::min(1.0f, peak);
  samples.clear();
}
