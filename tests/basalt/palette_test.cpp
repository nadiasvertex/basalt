#include <catch2/catch_test_macros.hpp>

#include "basalt/widgets/palette.h"
#include "basalt/widgets/stack.h"

#include <string>
#include <vector>

#include "text/font_support.h"
#include "ui_fixture.h"

using namespace basalt;
using namespace basalt::testing;

namespace {

auto sample() -> std::vector<palette_entry> {
  return {{"file.open", "Open…", "⌘O"}, {"file.save", "Save", "⌘S  :w"}, {"file.quit", "Quit", ""}};
}

struct fixture {
  fixture() : f({600, 400}) {
    shown = &f.tree.emplace_root<stack>().emplace_child<palette>();
    shown->set_entries(sample());
    shown->set_on_choose([this](std::string const &id) { chosen.push_back(id); });
    shown->set_on_query_change([this](std::string const &text) { queries.push_back(text); });
    f.layout();
    shown->focus_query();
  }

  ui f;
  palette *shown = nullptr;
  std::vector<std::string> chosen;
  std::vector<std::string> queries;
};

} // namespace

TEST_CASE("the palette lists one row per entry below the search box", "[palette]") {
  fixture f;
  REQUIRE(f.shown->child_count() == 3);
  REQUIRE(f.shown->child(2).child(0).child_count() == 3);
  REQUIRE(f.shown->selected_index() == 0);
}

TEST_CASE("arrow keys move the selection and wrap", "[palette]") {
  fixture f;
  f.f.tap(key::down);
  REQUIRE(f.shown->selected_index() == 1);
  f.f.tap(key::up);
  f.f.tap(key::up);
  REQUIRE(f.shown->selected_index() == 2);
  f.f.tap(key::down);
  REQUIRE(f.shown->selected_index() == 0);
}

TEST_CASE("Enter chooses the selected entry", "[palette]") {
  fixture f;
  f.f.tap(key::down);
  f.f.tap(key::enter);
  REQUIRE(f.chosen == std::vector<std::string>{"file.save"});
}

TEST_CASE("typing reports the query", "[palette]") {
  fixture f;
  f.f.type("sa");
  REQUIRE_FALSE(f.queries.empty());
  REQUIRE(f.queries.back() == "sa");
  REQUIRE(f.shown->query() == "sa");
}

TEST_CASE("clicking a row chooses it", "[palette]") {
  fixture f;
  f.f.click(f.shown->child(2).child(0).child(2).bounds_in_root().center());
  REQUIRE(f.chosen == std::vector<std::string>{"file.quit"});
}

TEST_CASE("an empty list shows a message and chooses nothing", "[palette]") {
  fixture f;
  f.shown->set_entries({});
  f.f.layout();
  REQUIRE(f.shown->child(2).child(0).child_count() == 1);
  f.f.tap(key::enter);
  REQUIRE(f.chosen.empty());
}

TEST_CASE("only a window of rows is shown and follows the selection", "[palette]") {
  fixture f;
  std::vector<palette_entry> many;
  for (int i = 0; i < 25; ++i) {
    many.push_back({"c" + std::to_string(i), "Command " + std::to_string(i), ""});
  }
  f.shown->set_entries(many);
  REQUIRE(f.shown->child(2).child(0).child_count() == palette::visible_rows);
  f.f.tap(key::up);
  REQUIRE(f.shown->selected_index() == 24);
  REQUIRE(f.shown->child(2).child(0).child_count() == palette::visible_rows);
  f.f.tap(key::enter);
  REQUIRE(f.chosen == std::vector<std::string>{"c24"});
}

TEST_CASE("a long detail neither widens the palette nor crowds out its whole text", "[palette]") {
  text::text_shaper shaper{basalt::test::bundled_fonts()};
  fixture f;
  f.f.tree.set_text_shaper(&shaper);
  auto const wanted_width = [&] { return f.shown->measure(constraints::loose({1400, 600})).width; };
  f.shown->set_entries({{"a", "Article.Title", "Short."}});
  f.f.layout();
  float const narrow = wanted_width();
  CHECK(narrow < 700);
  auto &list = f.shown->child(2);
  auto &full = list.child(1);
  CHECK(full.bounds().extent.height == 0);

  std::string meaning;
  for (auto i = 0; i < 40; ++i) {
    meaning += "describes the title of the article ";
  }
  f.shown->set_entries({{"a", "Article.Title", "Short."}, {"b", "Article.AliasTitle", meaning}});
  f.f.layout();
  CHECK(wanted_width() == narrow);
  CHECK(full.bounds().extent.height == 0);
  // A detail drawn whole would be aligned to the end and start left of its row.
  for (auto const &command : f.f.commands()) {
    if (auto const *const glyphs = std::get_if<draw_glyph_run_command>(&command)) {
      CHECK(glyphs->origin.x >= 0);
    }
  }
  f.f.tap(key::down);
  f.f.layout();
  CHECK(full.bounds().extent.height > list.child(0).child(1).bounds().extent.height);
  CHECK(wanted_width() == narrow);
}

TEST_CASE("a heading says what is asked and names the search box", "[palette]") {
  fixture f;
  auto &heading = f.shown->child(0);
  CHECK_FALSE(heading.visible());
  f.shown->set_heading("Add a text element", "Text of the element");
  f.f.layout();
  REQUIRE(heading.visible());
  CHECK(heading.bounds().extent.height > 0);
  CHECK(heading.bounds_in_root().origin.y < f.shown->child(1).bounds_in_root().origin.y);
  CHECK(static_cast<label &>(heading.child(0)).text() == "Add a text element");
  CHECK(static_cast<label &>(heading.child(1)).text() == "Text of the element");
  CHECK(f.shown->child(1).accessibility_info().name == "Text of the element");

  f.shown->set_heading({}, {});
  CHECK_FALSE(heading.visible());
}
