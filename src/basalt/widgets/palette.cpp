#include "basalt/widgets/palette.h"

#include "basalt/event_router.h"
#include "basalt/render_context.h"
#include "basalt/widget_tree.h"
#include "basalt/widgets/label.h"
#include "basalt/widgets/text_line.h"

#include <algorithm>
#include <utility>
#include <variant>

namespace basalt {

namespace {

// The widest a row asks the palette to be: the width of the search box.
constexpr float row_width = 560;

auto is_continuation(char c) -> bool { return (static_cast<unsigned char>(c) & 0xC0u) == 0x80u; }

// `text` when it fits in `width`, or else its longest start that fits before an ellipsis.
auto elided(widget const &owner, std::string const &text, text_role role, float width)
    -> std::string {
  text_line line(text, role);
  if (line.measure(owner).width <= width) {
    return text;
  }
  std::vector<std::size_t> cuts;
  for (std::size_t at = 0; at < text.size(); ++at) {
    if (!is_continuation(text[at])) {
      cuts.push_back(at);
    }
  }
  // Find the longest cut that still fits before the ellipsis.
  std::size_t low = 0;
  std::size_t high = cuts.empty() ? 0 : cuts.size() - 1;
  while (low < high) {
    std::size_t const mid = (low + high + 1) / 2;
    line.set_text(text.substr(0, cuts[mid]) + "\u2026");
    if (line.measure(owner).width <= width) {
      low = mid;
    } else {
      high = mid - 1;
    }
  }
  return (cuts.empty() ? std::string() : text.substr(0, cuts[low])) + "\u2026";
}

// `text` as lines no wider than `width`, broken at spaces. A longer word keeps its own line.
auto wrapped(widget const &owner, std::string const &text, text_role role, float width)
    -> std::vector<std::string> {
  std::vector<std::string> lines;
  std::string line;
  for (std::size_t start = 0; start < text.size();) {
    auto const end = std::min(text.find(' ', start), text.size());
    auto const word = text.substr(start, end - start);
    start = end + 1;
    if (word.empty()) {
      continue;
    }
    auto const longer = line.empty() ? word : line + " " + word;
    if (!line.empty() && text_line(longer, role).measure(owner).width > width) {
      lines.push_back(std::move(line));
      line = word;
    } else {
      line = longer;
    }
  }
  if (!line.empty()) {
    lines.push_back(std::move(line));
  }
  return lines;
}

// What a row needs to show its label, category and detail side by side.
auto full_row_width(widget const &owner, palette_entry const &entry) -> float {
  auto const &sizes = owner.theme().sizes;
  float const gap = owner.resolve(sizes.gap_horizontal_text_text);
  float width = 2 * owner.resolve(sizes.inset_horizontal_list_item) +
                text_line(entry.label, text_role::body).measure(owner).width;
  for (auto const *const extra : {&entry.category, &entry.state, &entry.detail}) {
    if (!extra->empty()) {
      width += gap + text_line(*extra, text_role::small).measure(owner).width;
    }
  }
  return width;
}

} // namespace

class palette_row : public widget {
public:
  palette_row(palette_entry entry, std::size_t index, bool selected)
      : label_(entry.label, text_role::body), category_(entry.category, text_role::small),
        detail_({}, text_role::small),
        trailing_(entry.state.empty()    ? entry.detail
                  : entry.detail.empty() ? entry.state
                                         : entry.state + "   " + entry.detail),
        entry_(std::move(entry)), index_(index), selected_(selected) {
    set_minimum_target(true);
  }

  [[nodiscard]] auto accessibility_info() const -> accessibility::info override {
    accessibility::info details;
    details.kind = accessibility::role::list_item;
    details.name = entry_.label;
    details.keyboard_shortcut = entry_.detail;
    details.selected = selected_;
    details.actions = {accessibility::action::press, accessibility::action::select};
    return details;
  }

protected:
  auto on_event(event_context &, event const &e) -> bool override {
    auto const *const p = std::get_if<pointer_event>(&e);
    if (p == nullptr || p->button != pointer_button::primary) {
      return false;
    }
    if (p->action == pointer_action::down) {
      return true;
    }
    if (p->action == pointer_action::up) {
      if (interaction().pressed) {
        choose();
      }
      return true;
    }
    return false;
  }

  auto on_accessibility_action(accessibility::action_request const &request) -> bool override {
    if (request.kind == accessibility::action::press ||
        request.kind == accessibility::action::select) {
      choose();
      return true;
    }
    return false;
  }

  [[nodiscard]] auto on_measure(constraints const &) const -> basalt::size override {
    auto const &sizes = theme().sizes;
    basalt::size const label = label_.measure(*this);
    // A long detail is cut to fit, so it does not widen the palette.
    float const unclipped = full_row_width(*this, entry_);
    float const leading = 2 * resolve(sizes.inset_horizontal_list_item) + label.width;
    float const width = std::max(leading, std::min(unclipped, resolve(fixed(row_width))));
    return {width, std::max(label.height + 2 * resolve(sizes.inset_vertical_list_item_text),
                            resolve(sizes.dimension_height_element_min))};
  }

  auto on_paint(render_context &context) const -> void override {
    if (tree() == nullptr) {
      return;
    }
    basalt::theme const &t = theme();
    rect const area{{}, bounds().extent};
    if (selected_) {
      context.fill_rect(area, t.colors.background_accent_subdued);
    } else if (interaction().hovered) {
      context.fill_rect(area, t.colors.background_accent_transparent_hover);
    }
    float const inset_x = resolve(t.sizes.inset_horizontal_list_item);
    rect const text_area{{inset_x, 0}, {area.width() - 2 * inset_x, area.height()}};
    label_.draw_in(context, *this, text_area,
                   entry_.dimmed ? t.colors.text_subdued : t.colors.text_default);
    if (!entry_.category.empty()) {
      float const shift = label_.measure(*this).width + resolve(t.sizes.gap_horizontal_text_text);
      category_.draw_in(context, *this,
                        {{text_area.origin.x + shift, text_area.origin.y},
                         {std::max(0.0f, text_area.width() - shift), text_area.height()}},
                        t.colors.text_subdued);
    }
    float const gap = resolve(t.sizes.gap_horizontal_text_text);
    float const taken = label_.measure(*this).width +
                        (entry_.category.empty() ? 0 : gap + category_.measure(*this).width) + gap;
    float const room = std::max(0.0f, text_area.width() - taken);
    (void)detail_.set_text(elided(*this, trailing_, text_role::small, room));
    detail_.draw_in(context, *this, text_area, t.colors.text_subdued, alignment::end);
  }

private:
  auto choose() -> void {
    if (auto *const owner = find_ancestor<palette>()) {
      owner->row_chosen(index_);
    }
  }

  text_line label_;
  text_line category_;
  // Holds what fits of `trailing_` at the width last painted.
  mutable text_line detail_;
  std::string trailing_;
  palette_entry entry_;
  std::size_t index_;
  bool selected_;
};

// The whole detail of the selected entry, when its row cannot show all of it.
class palette_detail : public widget {
public:
  auto set_entry(palette_entry entry) -> void {
    entry_ = std::move(entry);
    invalidate_layout();
    invalidate_paint();
  }

protected:
  [[nodiscard]] auto on_measure(constraints const &limits) const -> basalt::size override {
    if (!limits.bounded_width()) {
      return {};
    }
    // Wraps at the width the rows have, and asks for no width of its own.
    auto const lines = lines_for(std::min(limits.max.width, resolve(fixed(row_width))));
    if (lines.empty()) {
      return {};
    }
    float const line = text_line("Ag", text_role::small).measure(*this).height;
    return {0, static_cast<float>(lines.size()) * line +
                   resolve(theme().sizes.inset_vertical_list_item_text)};
  }

  auto on_paint(render_context &context) const -> void override {
    if (tree() == nullptr) {
      return;
    }
    basalt::theme const &t = theme();
    float const inset_x = resolve(t.sizes.inset_horizontal_list_item);
    float y = resolve(t.sizes.inset_vertical_list_item_text);
    if (bounds().extent.height > 0) {
      // Sets the text apart from the last row.
      context.fill_rect({{0, 0}, {bounds().extent.width, device_stroke_width(fixed(1), scale())}},
                        t.colors.border_default);
    }
    for (auto const &text : lines_for(bounds().extent.width)) {
      text_line const line(text, text_role::small);
      line.draw(context, *this, {inset_x, y}, t.colors.text_subdued);
      y += line.measure(*this).height;
    }
  }

private:
  [[nodiscard]] auto lines_for(float width) const -> std::vector<std::string> {
    if (tree() == nullptr || entry_.detail.empty() || full_row_width(*this, entry_) <= width) {
      return {};
    }
    float const inset_x = resolve(theme().sizes.inset_horizontal_list_item);
    return wrapped(*this, entry_.detail, text_role::small, width - 2 * inset_x);
  }

  palette_entry entry_;
};

palette::palette(std::string name) : box(axis::vertical), name_(std::move(name)) {
  auto const &sizes = tokens::medium_sizes;
  set_padding(length_insets::symmetric(sizes.inset_horizontal_dialog, fixed(8)));
  set_gap(fixed(8));
  set_focus_scope(focus_scope::group);

  heading_ = &emplace_child<box>(axis::vertical);
  title_ = &heading_->emplace_child<label>("", text_role::body_strong);
  prompt_ = &heading_->emplace_child<label>("", text_role::body);
  heading_->set_visible(false);

  field_ = &emplace_child<text_field>();
  field_->set_accessible_name(name_);
  field_->set_preferred_width(fixed(row_width));
  field_->set_on_change([this](std::string const &text) {
    if (on_query_change_) {
      auto const handler = on_query_change_;
      handler(text);
    }
  });
  field_->set_on_submit([this](std::string const &) { (void)choose_selected(); });

  auto &list = emplace_child<box>(axis::vertical);
  rows_ = &list.emplace_child<box>(axis::vertical);
  detail_ = &list.emplace_child<palette_detail>();
  rebuild_rows();
}

auto palette::set_heading(std::string title, std::string prompt) -> void {
  title_->set_visible(!title.empty());
  prompt_->set_visible(!prompt.empty());
  heading_->set_visible(!title.empty() || !prompt.empty());
  field_->set_accessible_name(prompt.empty() ? name_ : prompt);
  title_->set_text(std::move(title));
  prompt_->set_text(std::move(prompt));
  invalidate_content();
}

auto palette::set_entries(std::vector<palette_entry> entries) -> void {
  entries_ = std::move(entries);
  selected_ = 0;
  first_visible_ = 0;
  rebuild_rows();
}

auto palette::set_empty_message(std::string message) -> void {
  empty_message_ = std::move(message);
  if (entries_.empty()) {
    rebuild_rows();
  }
}

auto palette::select(std::size_t index) -> bool {
  if (index >= entries_.size()) {
    return false;
  }
  selected_ = index;
  if (selected_ < first_visible_) {
    first_visible_ = selected_;
  } else if (selected_ >= first_visible_ + visible_rows) {
    first_visible_ = selected_ + 1 - visible_rows;
  }
  rebuild_rows();
  return true;
}

auto palette::move_selection(int delta) -> void {
  if (entries_.empty()) {
    return;
  }
  // Wraps at both ends, as menus do.
  auto const count = static_cast<long long>(entries_.size());
  auto next = (static_cast<long long>(selected_) + delta) % count;
  if (next < 0) {
    next += count;
  }
  (void)select(static_cast<std::size_t>(next));
}

auto palette::choose_selected() -> bool {
  if (selected_ >= entries_.size()) {
    return false;
  }
  row_chosen(selected_);
  return true;
}

auto palette::row_chosen(std::size_t entry_index) -> void {
  if (entry_index >= entries_.size() || !on_choose_) {
    return;
  }
  // The handler may dismiss the palette, so work from copies.
  auto const handler = on_choose_;
  auto const id = entries_[entry_index].id;
  handler(id);
}

auto palette::rebuild_rows() -> void {
  while (rows_->child_count() > 0) {
    (void)rows_->remove_child(rows_->child(rows_->child_count() - 1));
  }
  if (entries_.empty()) {
    rows_->emplace_child<label>(empty_message_);
  } else {
    auto const last = std::min(entries_.size(), first_visible_ + visible_rows);
    for (std::size_t i = first_visible_; i < last; ++i) {
      rows_->emplace_child<palette_row>(entries_[i], i, i == selected_);
    }
  }
  detail_->set_entry(selected_ < entries_.size() ? entries_[selected_] : palette_entry{});
  invalidate_content();
}

auto palette::on_event(event_context &, event const &e) -> bool {
  auto const *const k = std::get_if<key_event>(&e);
  if (k == nullptr || !k->pressed || k->modifiers != modifier::none) {
    return false;
  }
  switch (k->code) {
  case key::up:
    move_selection(-1);
    return true;
  case key::down:
    move_selection(1);
    return true;
  case key::page_up:
    move_selection(-static_cast<int>(visible_rows));
    return true;
  case key::page_down:
    move_selection(static_cast<int>(visible_rows));
    return true;
  default:
    return false;
  }
}

auto palette::on_paint(render_context &context) const -> void {
  if (tree() == nullptr) {
    return;
  }
  basalt::theme const &t = theme();
  rect const area{{}, bounds().extent};
  float const radius = resolve(t.sizes.radius_panel);
  float const width = device_stroke_width(fixed(1), scale());
  context.fill_rounded_rect(area, radius, t.colors.background_dialog);
  context.stroke_rounded_rect(inset(area, insets::uniform(width / 2)), radius,
                              t.colors.border_default, width);
}

auto palette::accessibility_info() const -> accessibility::info {
  accessibility::info details;
  details.kind = accessibility::role::dialog;
  details.name = name_;
  return details;
}

} // namespace basalt
