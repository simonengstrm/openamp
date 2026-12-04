#pragma once
#include <string>
#include <vector>

#include "engine/cabinet.h"

namespace amp {

struct CabinetModel {
  std::string name;
  ImpulseResponse response;
};

// The cabinets that come with the app. Not recordings, but filters that follow the
// typical curve of each kind.
const std::vector<CabinetModel>& cabinetModels();

}  // namespace amp
