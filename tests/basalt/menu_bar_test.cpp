#include <catch2/catch_test_macros.hpp>

#include "basalt/widgets/menu.h"
#include "basalt/widgets/menu_bar.h"
#include "basalt/widgets/overlay_host.h"

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "ui_fixture.h"

using namespace basalt;
using namespace basalt::testing;

namespace {

struct fixture {
  fixture() {
    host = &f.tree.emplace_root<overlay_host>();
    bar = &host->set_content(std::make_unique<menu_bar>());
    for (std::string const title : std::array{"File", "Edit", "View"}) {
      bar->add_menu(title, [this, title](menu &m) {
        opened.push_back(title);
        m.add_item(title + ".item", "Item");
      });
    }
    f.layout();
  }

  [[nodiscard]] auto title(std::size_t index) const -> point {
    return bar->child(index).bounds_in_root().center();
  }

  ui f;
  overlay_host *host = nullptr;
  menu_bar *bar = nullptr;
  std::vector<std::string> opened;
};

} // namespace

TEST_CASE("a press on a title opens its menu", "[menu_bar]") {
  fixture f;
  f.f.click(f.title(0));
  REQUIRE(f.bar->is_open());
  REQUIRE(f.opened == std::vector<std::string>{"File"});
}

TEST_CASE("with a menu open, a press on another title opens that menu", "[menu_bar]") {
  fixture f;
  f.f.click(f.title(0));
  f.f.click(f.title(1));
  REQUIRE(f.bar->is_open());
  REQUIRE(f.host->overlay_count() == 1);
  REQUIRE(f.opened == std::vector<std::string>{"File", "Edit"});
}

TEST_CASE("with a menu open, moving over another title opens that menu", "[menu_bar]") {
  fixture f;
  f.f.click(f.title(0));
  f.f.send(move(f.title(2)));
  REQUIRE(f.bar->is_open());
  REQUIRE(f.host->overlay_count() == 1);
  REQUIRE(f.opened == std::vector<std::string>{"File", "View"});

  f.f.send(move(f.title(2)));
  REQUIRE(f.opened == std::vector<std::string>{"File", "View"});
}

TEST_CASE("a press on the open menu's title closes it", "[menu_bar]") {
  fixture f;
  f.f.click(f.title(0));
  f.f.click(f.title(0));
  REQUIRE_FALSE(f.bar->is_open());
  REQUIRE(f.host->overlay_count() == 0);
  REQUIRE(f.opened == std::vector<std::string>{"File"});
}

TEST_CASE("a press away from the titles and the menu closes the menu", "[menu_bar]") {
  fixture f;
  f.f.click(f.title(0));
  point const away{390, 290};
  f.f.send(move(away));
  REQUIRE(f.bar->is_open());
  f.f.click(away);
  REQUIRE_FALSE(f.bar->is_open());
  REQUIRE(f.opened == std::vector<std::string>{"File"});
}

TEST_CASE("moving over a title opens nothing while no menu is open", "[menu_bar]") {
  fixture f;
  f.f.send(move(f.title(1)));
  REQUIRE_FALSE(f.bar->is_open());
  REQUIRE(f.opened.empty());
}
