// The pedal library, presets and going back and forth between them.
//
//     board_test <folder with the example pedals> <folder with the example presets>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "board/home_folder.h"
#include "board/pedal_library.h"
#include "board/placement.h"
#include "board/preset.h"
#include "board/preset_folder.h"
#include "board/session.h"
#include "engine/engine.h"
#include "script/script_folder.h"
#include "text/print.h"

namespace {

using amp::Preset;
using amp::PresetFolder;

constexpr double sampleRate = 48000.0;
int failures = 0;

#define CHECK(condition)                                          \
  do {                                                            \
    if (!(condition)) {                                           \
      amp::println("  FAILED line {}: {}", __LINE__, #condition); \
      failures++;                                                 \
    }                                                             \
  } while (false)

// Everything the app has, on folders of its own.
struct App {
  App(const std::filesystem::path& pedals, const std::filesystem::path& presetFolder)
      : scripts(pedals, engine.chain(), sampleRate), presets(presetFolder) {
    engine.prepare(sampleRate);
    scripts.scan();
  }

  std::string board() { return capture(engine).toText(); }

  amp::Engine engine;
  amp::script::ScriptFolder scripts;
  amp::CabinetFolder cabinets{"no such folder"};
  amp::PedalLibrary library{scripts, cabinets};
  PresetFolder presets;
  amp::Session session{engine, library, presets};
};

std::filesystem::path emptyFolder(const char* name) {
  const auto folder = std::filesystem::temp_directory_path() / "amp_board_test" / name;
  std::filesystem::remove_all(folder);
  return folder;
}

void libraryMakesEveryPedal(const std::filesystem::path& pedals) {
  App app(pedals, emptyFolder("library"));
  CHECK(app.library.builtIn().size() == 6);
  CHECK(app.library.scripts().size() >= 4);
  auto entries = app.library.builtIn();
  const auto scripts = app.library.scripts();
  entries.insert(entries.end(), scripts.begin(), scripts.end());
  CHECK(app.library.cabinets().size() == 3);
  const auto cabinets = app.library.cabinets();
  entries.insert(entries.end(), cabinets.begin(), cabinets.end());
  for (const auto& entry : entries) {
    const auto pedal = app.library.create(entry.type);
    CHECK(pedal && pedal->type() == entry.type && pedal->name() == entry.name);
  }
  CHECK(!app.library.create("builtin:Nope") && !app.library.create("script:nope"));
  CHECK(!app.library.create("") && !app.library.create("cabinet:nope"));
  CHECK(!app.library.create("ir:nope"));
  CHECK(amp::PedalLibrary::isCabinet("cabinet:4x12 closed"));
  CHECK(!amp::PedalLibrary::isCabinet("script:echo"));
}

void textComesBackTheSame(const std::filesystem::path& pedals) {
  App app(pedals, emptyFolder("text"));
  amp::PedalChain& chain = app.engine.chain();
  chain.insert(0, app.library.create("script:echo"));
  chain.insert(0, app.library.create("script:echo"));
  chain.insert(6, app.library.create("builtin:Amp"));
  chain.insert(7, app.library.create("cabinet:4x12 closed"));  // has "low cut"
  chain.at(0).setEnabled(true);
  app.engine.setGainDb(-3.7f);
  // Every knob at many positions: what is saved must load as exactly what it says.
  for (int step = 0; step <= 20; step++) {
    for (std::size_t slot = 0; slot < chain.size(); slot++) {
      for (std::size_t i = 0; i < chain.at(slot).knobs().size(); i++) {
        const auto& spec = chain.at(slot).knobs()[i];
        chain.at(slot).setKnob(i,
                               spec.min + (spec.max - spec.min) * static_cast<float>(step) / 20.0f);
      }
    }
    const std::string text = app.board();
    const auto preset = Preset::fromText(text);
    CHECK(preset && preset->toText() == text);
    if (!preset) return;
    app.session.clear();
    CHECK(chain.size() == 0);
    CHECK(amp::apply(*preset, app.engine, app.library).empty());
    CHECK(app.board() == text);
    CHECK(std::abs(app.engine.gainDb() + 3.7f) < 1e-3f);  // presets leave the volume alone
  }
  CHECK(chain.size() == 8 && chain.at(0).isEnabled() && !chain.at(1).isEnabled());
}

void readsTextCarefully() {
  const auto preset = Preset::fromText(
      "\xEF\xBB\xBF# a note\r\nvolume -6\r\n\r\npedal on script:my own pedal\r\n  pedal 0.5\r\n"
      "  volume 2\r\npedal off builtin:Gate");
  CHECK(preset && preset->pedals.size() == 2);
  if (preset && preset->pedals.size() == 2) {
    CHECK(preset->pedals[0].type == "script:my own pedal" && preset->pedals[0].enabled);
    CHECK(preset->pedals[0].knobs.size() == 2 && preset->pedals[0].knobs[0].second == 0.5f);
    CHECK(!preset->pedals[1].enabled && preset->pedals[1].knobs.empty());
  }
  CHECK(Preset::fromText("")->pedals.empty());
  // Presets from before 0.2 have a volume, which is passed over.
  CHECK(Preset::fromText("volume 900\n\npedal on builtin:Gate")->pedals.size() == 1);
  for (const std::string_view bad :
       {"volume", "volume loud", "volume nan", "volume inf", "gain 3", "pedal builtin:Gate",
        "pedal on builtin:Gate\n gain 1e99", "pedal on builtin:Gate\n gain 3 x", "\x01\x02 \xff"}) {
    CHECK(!Preset::fromText(bad));
  }
  std::string many;
  for (int i = 0; i < 1000; i++) many += "pedal on builtin:Gate\n";
  CHECK(!Preset::fromText(many));
}

void namesAreChecked() {
  for (const char* good : {"Lead", "Söndag kväll", "80's lead (bright)", "console", "a.b"}) {
    CHECK(PresetFolder::problemWith(good).empty());
  }
  for (const char* bad : {"", "a/b", "..\\up", "..", "what?", "con", "NUL.txt", "com1", " lead",
                          "lead ", "lead.", ".session", "tab\t"}) {
    CHECK(!PresetFolder::problemWith(bad).empty());
  }
  CHECK(!PresetFolder::problemWith(std::string(200, 'a')).empty());
}

void foldersKeepPresets() {
  const auto folder = emptyFolder("folder");
  PresetFolder presets(folder);
  CHECK(presets.names().empty());  // the folder doesn't even exist
  CHECK(!presets.load("Lead"));

  const Preset lead{.pedals = {{"builtin:Drive", true}}};
  CHECK(presets.save("Lead", lead) && presets.save("clean", {}) && presets.save("Söndag", {}));
  CHECK((presets.names() == std::vector<std::string>{"clean", "Lead", "Söndag"}));
  CHECK(presets.load("Lead") && presets.load("Lead")->pedals.size() == 1);
  CHECK(PresetFolder(folder).names() == presets.names());
  CHECK(!presets.save("../Lead", lead));

  CHECK(!presets.rename("Lead", "clean"));
  CHECK(!presets.rename("Lead", "a/b"));
  CHECK(presets.rename("Lead", "lead") && presets.rename("lead", "Solo"));
  CHECK(!presets.contains("Lead") && presets.load("Solo")->pedals.size() == 1);
  CHECK(presets.remove("Solo") && !presets.contains("Solo") && !presets.remove("Solo"));

  std::ofstream(folder / "Broken.preset") << "hello there";
  presets.refresh();
  const auto broken = presets.load("Broken");
  CHECK(!broken && broken.error().contains("line 1"));
  // Nothing but presets is left behind.
  for (const auto& entry : std::filesystem::directory_iterator(folder)) {
    CHECK(entry.path().extension() == ".preset");
  }
}

void presetsAreGrouped() {
  // As PresetFolder sorts them.
  const std::vector<std::string> names = {"Blues lead", "Crunch",      "Pop-punk clean",
                                          "Rock lead",  "rock rhythm", "Slow wah"};
  const auto groups = amp::groupPresets(names);
  CHECK(groups.size() == 2);
  CHECK(groups[0].name == "Rock");
  CHECK((groups[0].presets == std::vector<std::string>{"Rock lead", "rock rhythm"}));
  CHECK(groups[1].name.empty());
  CHECK((groups[1].presets ==
         std::vector<std::string>{"Blues lead", "Crunch", "Pop-punk clean", "Slow wah"}));
  CHECK(amp::groupPresets({}).empty());

  CHECK(amp::matchesSearch("Pop-punk rhythm", "PUNK"));
  CHECK(amp::matchesSearch("Rock lead", " lead  ro"));
  CHECK(!amp::matchesSearch("Rock lead", "rock rhythm"));
  CHECK(amp::matchesSearch("Rock lead", "  "));
}

void nothingUnsavedIsLost(const std::filesystem::path& pedals) {
  App app(pedals, emptyFolder("session"));
  amp::Session& session = app.session;
  amp::PedalChain& chain = app.engine.chain();
  CHECK(session.name().empty() && !session.isChanged());

  chain.at(1).setEnabled(true);
  CHECK(session.isChanged());
  CHECK(session.save("Crunch") && session.name() == "Crunch" && !session.isChanged());
  // The volume is the app's, and stays when the preset changes.
  app.engine.setGainDb(-5.0f);
  CHECK(!session.isChanged());
  const std::string crunch = app.board();

  session.clear();
  CHECK(!session.canGoBack());  // it was saved
  chain.insert(0, app.library.create("script:fuzz"));
  CHECK(session.save("Fuzz"));

  // Change one, look at the other, go back to the changes.
  chain.at(0).setKnob(0, 12.0f);
  const std::string changed = app.board();
  session.open("Crunch");
  CHECK(app.board() == crunch && session.name() == "Crunch" && !session.isChanged());
  CHECK(std::abs(app.engine.gainDb() + 5.0f) < 1e-3f);
  CHECK(session.canGoBack() && session.previousName() == "Fuzz");
  session.goBack();
  CHECK(app.board() == changed && session.name() == "Fuzz" && session.isChanged());
  CHECK(!session.canGoBack());

  // Opening the same one again undoes the changes, which can be undone too.
  session.open("Fuzz");
  CHECK(!session.isChanged() && session.canGoBack());
  session.goBack();
  CHECK(app.board() == changed);

  // A preset that can't be loaded leaves the board alone.
  session.open("Nope");
  CHECK(app.board() == changed && !session.message().empty());

  CHECK(session.rename("Fuzz", "Fuzzier") && session.name() == "Fuzzier");
  session.remove("Fuzzier");
  CHECK(session.name().empty() && session.isChanged() && app.board() == changed);
}

void missingPedalsAreNamed(const std::filesystem::path& pedals) {
  App app(pedals, emptyFolder("missing"));
  Preset preset{.pedals = {{"script:gone", true},
                           {"builtin:Drive", true, {{"gain", 10.0f}, {"old", 1.0f}}},
                           {"builtin:gone too", false}}};
  CHECK(app.presets.save("Old", preset));
  app.session.open("Old");
  CHECK(app.engine.chain().size() == 1 &&
        std::abs(app.engine.chain().at(0).knob(0) - 10.0f) < 1e-3f);
  CHECK(app.session.message().contains("gone, gone too"));
  CHECK(!app.session.isChanged());
}

void theBoardSurvivesARestart(const std::filesystem::path& pedals) {
  const auto folder = emptyFolder("restart");
  std::string board;
  {
    App app(pedals, folder);
    app.session.restore();
    CHECK(app.engine.chain().size() == 4 && app.session.message().empty());
    CHECK(app.session.save("Söndag"));
    app.engine.chain().move(0, 3);
    app.engine.chain().insert(2, app.library.create("script:echo"));
    board = app.board();
    app.engine.setGainDb(-12.414f);
    app.session.store();
  }
  {
    App app(pedals, folder);
    app.session.restore();
    CHECK(app.board() == board && app.session.name() == "Söndag" && app.session.isChanged());
    CHECK(std::abs(app.engine.gainDb() + 12.414f) < 1e-3f);
    CHECK(app.engine.isMuted());
    app.session.open("Söndag");
    app.session.store();
  }
  {
    App app(pedals, folder);
    app.session.restore();
    CHECK(app.session.name() == "Söndag" && !app.session.isChanged());
    app.session.goBack();  // nothing there, nothing happens
    CHECK(app.session.name() == "Söndag");
    // Not a pedal in sight: the name says which one, and it can be had back.
    app.engine.chain().insert(2, app.library.create("script:echo"));
    app.session.store();
  }
  {
    const auto noPedals = emptyFolder("no_pedals");
    App app(noPedals, folder);
    app.session.restore();
    CHECK(app.session.message().contains("echo") && app.session.canGoBack());
    std::filesystem::create_directories(noPedals);
    std::filesystem::copy(pedals / "echo.pedal", noPedals);
    app.scripts.scan();
    app.session.goBack();
    CHECK(app.engine.chain().size() == 5 && app.engine.chain().at(2).name() == "echo");
  }
  std::ofstream(folder / ".session") << "nonsense";
  App app(pedals, folder);
  app.session.restore();
  CHECK(app.engine.chain().size() == 4);
}

void findsItsFolders(const std::filesystem::path& pedals) {
  namespace fs = std::filesystem;
  const fs::path folder = emptyFolder("home");
  const fs::path here = folder / "here";
  const fs::path app = folder / "Test.app" / "MacOS";
  const fs::path user = folder / "music" / "user";
  fs::create_directories(here);
  fs::create_directories(app);
  CHECK(amp::findHome(here, app, user) == here);  // nothing anywhere

  const fs::path inside = folder / "Test.app" / "Resources";
  fs::create_directories(inside / "presets");
  fs::copy(pedals, inside / "pedals");
  CHECK(amp::findHome(here, app, user) == user);
  CHECK(fs::exists(user / "pedals" / "echo.pedal") && fs::exists(user / "presets"));
  fs::remove(user / "pedals" / "echo.pedal");
  CHECK(amp::findHome(here, app, user) == user);
  CHECK(!fs::exists(user / "pedals" / "echo.pedal"));  // stays deleted

  fs::create_directories(app / "pedals");
  CHECK(amp::findHome(here, app, user) == app);
  fs::create_directories(here / "pedals");
  CHECK(amp::findHome(here, app, user) == here);
}

// The knobs of the presets that come with the app exist and are within range.
void examplesFit(const std::filesystem::path& pedals, const std::filesystem::path& examples) {
  App app(pedals, examples);
  CHECK(app.presets.names().size() >= 4);
  for (const std::string& name : app.presets.names()) {
    const auto preset = app.presets.load(name);
    CHECK(preset);
    if (!preset) continue;
    CHECK(amp::apply(*preset, app.engine, app.library).empty());
    if (preset->toText() != app.board()) {
      amp::println("  FAILED \"{}\":\n{}\nturned into\n{}", name, preset->toText(), app.board());
      failures++;
    }
  }
}

// What is on the board, as orderTips() wants it.
std::vector<std::string> typesOf(amp::Engine& engine) {
  std::vector<std::string> types;
  for (std::size_t i = 0; i < engine.chain().size(); i++)
    types.push_back(engine.chain().at(i).type());
  return types;
}
std::vector<std::string> namesOf(amp::Engine& engine) {
  std::vector<std::string> names;
  for (std::size_t i = 0; i < engine.chain().size(); i++)
    names.push_back(engine.chain().at(i).name());
  return names;
}

void everyPedalHasAdvice(const std::filesystem::path& pedals) {
  App app(pedals, emptyFolder("advice"));
  for (const auto& entries :
       {app.library.builtIn(), app.library.scripts(), app.library.cabinets()}) {
    for (const amp::PedalLibrary::Entry& entry : entries) {
      const amp::PedalAdvice* advice = amp::adviceFor(entry.type);
      if (!advice || advice->what.empty() || advice->where.empty()) {
        amp::println("  FAILED no advice for {}", entry.type);
        failures++;
      }
    }
  }
  CHECK(!amp::adviceFor("script:something_of_my_own"));
}

void pedalsGoWhereTheyUsuallyGo() {
  using Types = std::vector<std::string>;
  const Types board = {"builtin:Gate", "builtin:Amp", "cabinet:4x12 closed", "builtin:Delay"};
  CHECK(amp::usualSlot(board, "script:overdrive") == 1);
  CHECK(amp::usualSlot(board, "script:reverb") == 4);
  CHECK(amp::usualSlot(board, "script:chorus") == 3);
  CHECK(amp::usualSlot(board, "builtin:Gate") == 1);
  CHECK(amp::usualSlot(board, "builtin:Looper") == 4);
  CHECK(amp::usualSlot(board, "script:mine") == 4);
  CHECK(amp::usualSlot({"builtin:Amp"}, "cabinet:2x12 open") == 1);
  CHECK(amp::usualSlot({"builtin:Amp"}, "ir:my room.wav") == 1);
  CHECK(amp::usualSlot({}, "builtin:Amp") == 0);
  // The user's own pedals don't move the others.
  CHECK(amp::usualSlot({"script:mine", "builtin:Delay"}, "builtin:Drive") == 1);
}

void oddOrdersGetATip() {
  const auto tips = [](std::vector<std::string> types) {
    std::vector<std::string> names;
    for (const std::string& type : types) names.push_back(type.substr(type.find(':') + 1));
    return amp::orderTips(types, names);
  };
  CHECK(tips({"builtin:Gate", "builtin:Amp", "cabinet:4x12 closed", "builtin:Delay"}).empty());
  CHECK(tips({}).empty());
  CHECK(tips({"builtin:Amp"}).size() == 1);
  CHECK(tips({"cabinet:4x12 closed", "builtin:Amp"}).size() == 1);
  // That is what an amp's effects loop does.
  CHECK(tips({"builtin:Amp", "builtin:Delay", "cabinet:4x12 closed"}).empty());
  CHECK(tips({"builtin:Drive"}).empty());  // a fizzy sound may be just what someone wants
  const auto echo = tips({"script:echo", "builtin:Amp", "cabinet:1x12 combo"});
  CHECK(echo.size() == 1 && echo[0].starts_with("The echo comes before the Amp"));
  CHECK(tips({"script:reverb", "builtin:Delay", "builtin:Gate"}).size() == 1);
  CHECK(tips({"script:reverb", "builtin:Gate", "builtin:Drive", "builtin:Gate"}).size() == 2);
}

// The presets that come with the app set a good example.
void examplesNeedNoTips(const std::filesystem::path& pedals,
                        const std::filesystem::path& examples) {
  App app(pedals, examples);
  for (const std::string& name : app.presets.names()) {
    const auto preset = app.presets.load(name);
    if (!preset) continue;
    amp::apply(*preset, app.engine, app.library);
    for (const std::string& tip : amp::orderTips(typesOf(app.engine), namesOf(app.engine))) {
      amp::println("  FAILED \"{}\": {}", name, tip);
      failures++;
    }
  }
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc != 3) {
    amp::println(stderr, "usage: board_test <example pedals> <example presets>");
    return EXIT_FAILURE;
  }
  const std::filesystem::path pedals = argv[1];
  const auto test = [](const char* name, auto&& body) {
    amp::println("{}", name);
    body();
  };
  test("the library makes every pedal", [&] { libraryMakesEveryPedal(pedals); });
  test("text comes back the same", [&] { textComesBackTheSame(pedals); });
  test("reads text carefully", readsTextCarefully);
  test("names are checked", namesAreChecked);
  test("folders keep presets", foldersKeepPresets);
  test("presets are grouped", presetsAreGrouped);
  test("nothing unsaved is lost", [&] { nothingUnsavedIsLost(pedals); });
  test("missing pedals are named", [&] { missingPedalsAreNamed(pedals); });
  test("the board survives a restart", [&] { theBoardSurvivesARestart(pedals); });
  test("finds its folders", [&] { findsItsFolders(pedals); });
  test("examples fit", [&] { examplesFit(pedals, argv[2]); });
  test("every pedal has advice", [&] { everyPedalHasAdvice(pedals); });
  test("pedals go where they usually go", pedalsGoWhereTheyUsuallyGo);
  test("odd orders get a tip", oddOrdersGetATip);
  test("examples need no tips", [&] { examplesNeedNoTips(pedals, argv[2]); });
  std::filesystem::remove_all(std::filesystem::temp_directory_path() / "amp_board_test");

  if (failures) {
    amp::println("\n{} check(s) failed", failures);
    return EXIT_FAILURE;
  }
  amp::println("\nall passed");
  return EXIT_SUCCESS;
}
