#include "pedal_library.h"

#include <string_view>

#include "engine/pedals.h"

namespace amp {

namespace {

constexpr std::string_view scriptPrefix = "script:";

}  // namespace

PedalLibrary::PedalLibrary(const script::ScriptFolder& scripts) : scripts_(scripts) {
  for (const auto& pedal : makePedals()) builtIn_.push_back({pedal->type(), pedal->name()});
}

std::vector<PedalLibrary::Entry> PedalLibrary::scripts() const {
  std::vector<Entry> entries;
  for (const std::string& name : scripts_.names()) {
    entries.push_back({std::string(scriptPrefix) + name, name});
  }
  return entries;
}

std::shared_ptr<Pedal> PedalLibrary::create(const std::string& type) const {
  if (type.starts_with(scriptPrefix)) return scripts_.create(type.substr(scriptPrefix.size()));
  for (auto& pedal : makePedals()) {
    if (pedal->type() == type) return pedal;
  }
  return nullptr;
}

}  // namespace amp
