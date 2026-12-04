#include "board_edits.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace amp {

void BoardEdits::add(const std::string& type, std::size_t slot) {
  pending_ = [this, type, slot] {
    auto pedal = library_.create(type);
    if (!pedal || slot > chain_.size()) return;
    // Whoever puts a pedal on the board wants to hear it.
    pedal->setEnabled(true);
    chain_.insert(slot, std::move(pedal));
    added_ = slot;
  };
}

void BoardEdits::move(std::size_t from, std::size_t to) {
  pending_ = [this, from, to] {
    if (from < chain_.size() && to < chain_.size()) chain_.move(from, to);
  };
}

void BoardEdits::remove(std::size_t slot) {
  pending_ = [this, slot] {
    if (slot < chain_.size()) chain_.remove(slot);
  };
}

void BoardEdits::stepCabinet(std::size_t slot, int step) {
  pending_ = [this, slot, step] {
    if (slot >= chain_.size()) return;
    const std::vector<PedalLibrary::Entry> all = library_.cabinets();
    const auto count = static_cast<int>(all.size());
    const auto found = std::ranges::find(all, chain_.at(slot).type(), &PedalLibrary::Entry::type);
    // If its file is gone, start from the end that the step leads away from.
    int index = found != all.end() ? static_cast<int>(found - all.begin()) : (step > 0 ? -1 : 0);
    constexpr int maxTries = 10;
    for (int i = 0; i < maxTries; i++) {
      index = ((index + step) % count + count) % count;
      if (auto cabinet = library_.create(all[static_cast<std::size_t>(index)].type)) {
        chain_.replace(slot, std::move(cabinet));
        return;
      }
    }
  };
}

void BoardEdits::setCabinet(std::size_t slot, const std::string& type) {
  pending_ = [this, slot, type] {
    if (slot >= chain_.size()) return;
    if (auto cabinet = library_.create(type)) chain_.replace(slot, std::move(cabinet));
  };
}

void BoardEdits::apply() {
  if (const auto pending = std::exchange(pending_, nullptr)) pending();
}

std::optional<std::size_t> BoardEdits::takeAdded() { return std::exchange(added_, std::nullopt); }

}  // namespace amp
