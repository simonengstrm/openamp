#pragma once
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "engine/cabinet.h"

namespace amp {

// Impulse responses as WAV files, the format that cabinets are shared and sold in.
// Packs of them come in folders, so subfolders count.
class CabinetFolder {
 public:
  struct Problem {
    std::string file;
    std::string message;
  };

  explicit CabinetFolder(std::filesystem::path folder);

  // Only looks for files. They are read when a cabinet is made, because there may
  // be hundreds.
  void refresh();

  // Without the extension, with the subfolder: "Pack/Microphone 1".
  std::vector<std::string> names() const;

  // Null if there is no such file or if it can't be used, which then is among the
  // problems until it is gone or works.
  std::shared_ptr<Cabinet> create(const std::string& type, const std::string& name);
  std::vector<Problem> problems() const;

 private:
  std::filesystem::path folder_;
  std::map<std::string, std::filesystem::path> files_;
  std::map<std::string, std::string> problems_;
};

}  // namespace amp
