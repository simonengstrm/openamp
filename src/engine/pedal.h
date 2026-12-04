#pragma once
#include <atomic>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "smoothed_value.h"

namespace amp {

struct KnobSpec {
  std::string name;
  float min;
  float max;
  float initial;
  std::string unit = {};
  // Equal turns multiply the value instead of adding to it, which is how
  // frequencies are heard. Needs min > 0.
  bool logarithmic = false;
  double smoothingSeconds = 0.005;
};

// How far the knob is turned, 0..1, for a value in its range and the other way round.
float toPosition(const KnobSpec& spec, float value);
float toValue(const KnobSpec& spec, float position);

// One effect. A subclass describes its knobs and turns one sample into the next;
// this class takes care of bypassing, of gliding the knobs and of threads.
//
// The setters may be called from any thread. prepare() must not overlap with
// process(), which belongs to the audio thread.
class Pedal {
 public:
  virtual ~Pedal() = default;
  Pedal(const Pedal&) = delete;
  Pedal& operator=(const Pedal&) = delete;

  // Which pedal this is, for finding or making another one like it, such as
  // "builtin:Drive" or "script:echo".
  const std::string& type() const { return type_; }
  const std::string& name() const { return name_; }
  std::span<const KnobSpec> knobs() const { return specs_; }

  // In the knob's own unit; clamped to its range.
  void setKnob(std::size_t index, float value);
  float knob(std::size_t index) const;

  void setEnabled(bool enabled) { enabled_.store(enabled, std::memory_order_relaxed); }
  bool isEnabled() const { return enabled_.load(std::memory_order_relaxed); }

  // True if the pedal gave up and now just passes its input on.
  virtual bool hasFailed() const { return false; }
  // True if it holds something that was played, and that another pedal of the same type
  // wouldn't have. Such a pedal isn't thrown away for a change of preset.
  virtual bool hasRecording() const { return false; }

  void prepare(double sampleRate);
  void process(float* samples, std::size_t frames) noexcept;

 protected:
  Pedal(std::string type, std::string name, std::vector<KnobSpec> specs);

  // Allocate here, and only here.
  virtual void onPrepare() {}
  // Before every block of samples, also while the pedal is off.
  virtual void beginBlock() noexcept {}
  // Forget all sound: called when the pedal has faded out, so that it doesn't
  // come back with an old echo.
  virtual void reset() noexcept = 0;
  virtual float tick(float x) noexcept = 0;

  // The smoothed value of a knob for the current sample. For use in tick().
  float value(std::size_t index) const noexcept { return knobs_[index].value; }
  double sampleRate() const noexcept { return sampleRate_; }

 private:
  struct Knob {
    std::atomic<float> target{0.0f};  // position, 0..1
    SmoothedValue smoother{0.0f};
    float position = 0.0f;
    float value = 0.0f;
  };

  std::string type_;
  std::string name_;
  std::vector<KnobSpec> specs_;
  std::vector<Knob> knobs_;
  std::atomic<bool> enabled_{false};
  double sampleRate_ = 48000.0;

  // Audio thread only.
  SmoothedValue mix_{0.0f};
  bool silent_ = true;
};

}  // namespace amp
