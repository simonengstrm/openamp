#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "engine/pedal.h"
#include "script/program.h"

namespace amp::script {

// A pedal whose sound comes from a compiled script.
class ScriptPedal : public Pedal {
 public:
  ScriptPedal(const std::string& name, Program program);

  // The script produced infinity or something that isn't a number. The pedal lets
  // its input through until it is switched off and on again.
  bool hasFailed() const override { return failed_.load(std::memory_order_relaxed); }

 protected:
  void onPrepare() override;
  void reset() noexcept override;
  float tick(float x) noexcept override;

 private:
  struct DelayLine {
    std::vector<float> samples;
    std::size_t position = 0;
    double maxDelay = 0.0;
  };
  // What a filter or oscillator remembers.
  struct Unit {
    double state1 = 0.0;
    double state2 = 0.0;
    double cutoff = -1.0;  // that `coefficient` was calculated for
    double coefficient = 0.0;
  };

  void run() noexcept;
  double filter(Op op, Unit& unit, double x, double cutoff, double resonance) const noexcept;
  static double read(const DelayLine& line, double delay) noexcept;

  Program program_;
  std::vector<double> registers_;
  std::vector<DelayLine> lines_;
  std::vector<Unit> units_;
  std::uint32_t random_ = 1;
  std::atomic<bool> failed_{false};
};

}  // namespace amp::script
