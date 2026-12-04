#include "pedal_library.h"

#include <string_view>

#include "cabinet/cabinet_models.h"
#include "engine/amp.h"
#include "engine/looper.h"
#include "engine/pedals.h"

namespace amp {

namespace {

constexpr std::string_view scriptPrefix = "script:";
constexpr std::string_view modelPrefix = "cabinet:";
constexpr std::string_view responsePrefix = "ir:";

std::vector<std::shared_ptr<Pedal>> makeBuiltIn(double roundTripSeconds) {
  auto pedals = makePedals();
  pedals.push_back(std::make_shared<Amp>());
  pedals.push_back(std::make_shared<Looper>(roundTripSeconds));
  return pedals;
}

}  // namespace

PedalLibrary::PedalLibrary(const script::ScriptFolder& scripts, CabinetFolder& cabinets,
                           double roundTripSeconds)
    : scripts_(scripts), cabinets_(cabinets), roundTripSeconds_(roundTripSeconds) {
  for (const auto& pedal : makeBuiltIn(roundTripSeconds)) {
    builtIn_.push_back({pedal->type(), pedal->name()});
  }
}

std::vector<PedalLibrary::Entry> PedalLibrary::scripts() const {
  std::vector<Entry> entries;
  for (const std::string& name : scripts_.names()) {
    entries.push_back({std::string(scriptPrefix) + name, name});
  }
  return entries;
}

std::vector<PedalLibrary::Entry> PedalLibrary::cabinets() const {
  std::vector<Entry> entries;
  for (const CabinetModel& model : cabinetModels()) {
    entries.push_back({std::string(modelPrefix) + model.name, model.name});
  }
  for (const std::string& name : cabinets_.names()) {
    entries.push_back({std::string(responsePrefix) + name, name});
  }
  return entries;
}

bool PedalLibrary::isCabinet(const std::string& type) {
  return type.starts_with(modelPrefix) || type.starts_with(responsePrefix);
}

std::shared_ptr<Pedal> PedalLibrary::create(const std::string& type) const {
  if (type.starts_with(scriptPrefix)) return scripts_.create(type.substr(scriptPrefix.size()));
  if (type.starts_with(responsePrefix)) {
    return cabinets_.create(type, type.substr(responsePrefix.size()));
  }
  if (type.starts_with(modelPrefix)) {
    for (const CabinetModel& model : cabinetModels()) {
      if (type.substr(modelPrefix.size()) == model.name) {
        return std::make_shared<Cabinet>(type, model.name, model.response);
      }
    }
    return nullptr;
  }
  for (auto& pedal : makeBuiltIn(roundTripSeconds_)) {
    if (pedal->type() == type) return pedal;
  }
  return nullptr;
}

}  // namespace amp
