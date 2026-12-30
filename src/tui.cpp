#include "tui.hpp"

#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace dining {

namespace {

// Standard 16-color ANSI styles for broad terminal compatibility
constexpr const char* kReset = "\x1b[0m";
constexpr const char* kDim = "\x1b[90m";
constexpr const char* kWhite = "\x1b[37m";
constexpr const char* kBoldWhite = "\x1b[1;97m";
constexpr const char* kCyan = "\x1b[36m";
constexpr const char* kBoldCyan = "\x1b[1;96m";
constexpr const char* kMagenta = "\x1b[35m";
constexpr const char* kBoldMagenta = "\x1b[1;95m";
constexpr const char* kYellow = "\x1b[33m";
constexpr const char* kBoldYellow = "\x1b[1;93m";
constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kBoldGreen = "\x1b[1;92m";

constexpr double kPi = 3.14159265358979323846;

struct Cell {
  std::string glyph = " ";
  std::string style;
};

// Splits a UTF-8 string into individual codepoint strings (single-width glyphs).
std::vector<std::string> split_utf8(const std::string& text) {
  std::vector<std::string> result;
  std::size_t i = 0;
  while (i < text.size()) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    std::size_t len = 1;
    if ((c & 0x80U) == 0x00U) {
      len = 1;
    } else if ((c & 0xE0U) == 0xC0U) {
      len = 2;
    } else if ((c & 0xF0U) == 0xE0U) {
      len = 3;
    } else if ((c & 0xF8U) == 0xF0U) {
      len = 4;
    }
    if (i + len > text.size()) {
      len = text.size() - i;
    }
    result.push_back(text.substr(i, len));
    i += len;
  }
  return result;
}

std::string fit_utf8(const std::string& text, std::size_t max_cols) {
  const auto glyphs = split_utf8(text);
  if (glyphs.size() <= max_cols) {
    return text;
  }
  std::string out;
  if (max_cols <= 1) {
    for (std::size_t i = 0; i < max_cols; ++i) {
      out += glyphs[i];
    }
    return out;
  }
  for (std::size_t i = 0; i < max_cols - 1; ++i) {
    out += glyphs[i];
  }
  out += "…";
  return out;
}

std::string format_seconds(int ms) {
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(1) << (static_cast<double>(ms) / 1000.0)
      << "s";
  return oss.str();
}

std::string fork_name(std::size_t idx) {
  return "F" + std::to_string(idx + 1);
}

std::string progress_bar(int elapsed_ms, int target_ms, int width) {
  if (target_ms <= 0 || width <= 0) {
    return std::string(static_cast<std::size_t>(std::max(0, width)), '.');
  }
  const double ratio =
      std::clamp(static_cast<double>(elapsed_ms) / static_cast<double>(target_ms),
                 0.0, 1.0);
  const int filled = static_cast<int>(std::round(ratio * width));
  std::string out;
  for (int i = 0; i < width; ++i) {
    out += (i < filled) ? "█" : "░";
  }
  return out;
}

class Canvas {
 public:
  Canvas(int width, int height)
      : width_(std::max(1, width)),
        height_(std::max(1, height)),
        cells_(static_cast<std::size_t>(height_),
               std::vector<Cell>(static_cast<std::size_t>(width_))) {}

  int width() const { return width_; }
  int height() const { return height_; }

  void put_cell(int x, int y, const std::string& glyph,
                const std::string& style) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
      return;
    }
    auto& cell =
        cells_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
    cell.glyph = glyph;
    cell.style = style;
  }

  void put_text(int x, int y, const std::string& text,
                const std::string& style) {
    if (y < 0 || y >= height_) {
      return;
    }
    const auto glyphs = split_utf8(text);
    int cx = x;
    for (const auto& g : glyphs) {
      if (cx >= width_) {
        break;
      }
      if (cx >= 0) {
        put_cell(cx, y, g, style);
      }
      ++cx;
    }
  }

  void put_centered(int cx, int y, const std::string& text,
                    const std::string& style) {
    const int len = static_cast<int>(split_utf8(text).size());
    put_text(cx - len / 2, y, text, style);
  }

  void draw_box(int x, int y, int w, int h, const std::string& border_style,
                bool clear_inside = true) {
    if (w < 2 || h < 2) {
      return;
    }
    put_cell(x, y, "╭", border_style);
    put_cell(x + w - 1, y, "╮", border_style);
    put_cell(x, y + h - 1, "╰", border_style);
    put_cell(x + w - 1, y + h - 1, "╯", border_style);

    for (int col = x + 1; col < x + w - 1; ++col) {
      put_cell(col, y, "─", border_style);
      put_cell(col, y + h - 1, "─", border_style);
    }
    for (int row = y + 1; row < y + h - 1; ++row) {
      put_cell(x, row, "│", border_style);
      put_cell(x + w - 1, row, "│", border_style);
      if (clear_inside) {
        for (int col = x + 1; col < x + w - 1; ++col) {
          put_cell(col, row, " ", "");
        }
      }
    }
  }

  void draw_line(int x0, int y0, int x1, int y1, const std::string& glyph,
                 const std::string& style) {
    int dx = std::abs(x1 - x0);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -std::abs(y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    while (true) {
      put_cell(x0, y0, glyph, style);
      if (x0 == x1 && y0 == y1) {
        break;
      }
      int e2 = 2 * err;
      if (e2 >= dy) {
        err += dy;
        x0 += sx;
      }
      if (e2 <= dx) {
        err += dx;
        y0 += sy;
      }
    }
  }

  void draw_table_ellipse(double cx, double cy, double rx, double ry,
                          const std::string& style) {
    const int y_min = static_cast<int>(std::ceil(cy - ry));
    const int y_max = static_cast<int>(std::floor(cy + ry));
    int prev_lx = -1;
    int prev_rx = -1;

    for (int y = y_min; y <= y_max; ++y) {
      const double dy = (static_cast<double>(y) - cy) / ry;
      const double inside = 1.0 - dy * dy;
      if (inside < 0.0) {
        continue;
      }
      const double dx = rx * std::sqrt(inside);
      const int lx = static_cast<int>(std::lround(cx - dx));
      const int rx_pos = static_cast<int>(std::lround(cx + dx));

      if (y == y_min || y == y_max) {
        for (int x = lx; x <= rx_pos; ++x) {
          put_cell(x, y, "─", style);
        }
      } else if (prev_lx >= 0) {
        // Fill horizontal transitions smoothly with ─ and pick edge strokes
        if (lx < prev_lx - 1) {
          for (int x = lx + 1; x < prev_lx; ++x) {
            put_cell(x, y, "─", style);
          }
          put_cell(lx, y, "╭", style);
        } else if (lx > prev_lx + 1) {
          put_cell(prev_lx, y, "╰", style);
          for (int x = prev_lx + 1; x <= lx; ++x) {
            put_cell(x, y, "─", style);
          }
        } else {
          put_cell(lx, y, (lx < prev_lx) ? "╱" : (lx > prev_lx ? "╲" : "│"),
                   style);
        }

        if (rx_pos > prev_rx + 1) {
          for (int x = prev_rx + 1; x < rx_pos; ++x) {
            put_cell(x, y, "─", style);
          }
          put_cell(rx_pos, y, "╮", style);
        } else if (rx_pos < prev_rx - 1) {
          for (int x = rx_pos; x < prev_rx; ++x) {
            put_cell(x, y, "─", style);
          }
          put_cell(prev_rx, y, "╯", style);
        } else {
          put_cell(rx_pos, y,
                   (rx_pos > prev_rx) ? "╲" : (rx_pos < prev_rx ? "╱" : "│"),
                   style);
        }
      } else {
        put_cell(lx, y, "│", style);
        put_cell(rx_pos, y, "│", style);
      }
      prev_lx = lx;
      prev_rx = rx_pos;
    }
  }

  std::string serialize() const {
    std::string out;
    out.reserve(static_cast<std::size_t>(width_ * height_ * 3));
    out += "\x1b[H";

    for (int y = 0; y < height_; ++y) {
      std::string active_style;
      for (int x = 0; x < width_; ++x) {
        const auto& cell =
            cells_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
        if (cell.style != active_style) {
          out += kReset;
          if (!cell.style.empty()) {
            out += cell.style;
          }
          active_style = cell.style;
        }
        out += cell.glyph;
      }
      if (!active_style.empty()) {
        out += kReset;
      }
      out += "\x1b[K";
      if (y + 1 < height_) {
        out += '\n';
      }
    }
    return out;
  }

 private:
  int width_;
  int height_;
  std::vector<std::vector<Cell>> cells_;
};

const char* state_border_style(PhilosopherState state) {
  switch (state) {
    case PhilosopherState::Thinking:
      return kCyan;
    case PhilosopherState::Hungry:
      return kMagenta;
    case PhilosopherState::HoldingFirstFork:
      return kBoldYellow;
    case PhilosopherState::Eating:
      return kBoldGreen;
  }
  return kWhite;
}

const char* state_label_style(PhilosopherState state) {
  switch (state) {
    case PhilosopherState::Thinking:
      return kBoldCyan;
    case PhilosopherState::Hungry:
      return kBoldMagenta;
    case PhilosopherState::HoldingFirstFork:
      return kBoldYellow;
    case PhilosopherState::Eating:
      return kBoldGreen;
  }
  return kWhite;
}

void draw_philosopher_card(Canvas& canvas, int x, int y, int w, int h,
                           const PhilosopherSnapshot& p) {
  const char* border = state_border_style(p.state);
  const char* label_style = state_label_style(p.state);

  canvas.draw_box(x, y, w, h, border, true);

  // Top title: philosopher name
  const std::string title =
      " " + fit_utf8(p.name, static_cast<std::size_t>(w - 4)) + " ";
  canvas.put_text(x + 1, y, title, kBoldWhite);

  // Row 1: State icon + status + timer
  std::string state_text;
  int display_ms = p.elapsed_ms;
  if (p.state == PhilosopherState::Thinking) {
    state_text = "○ THINK";
    display_ms = std::max(0, p.target_duration_ms - p.elapsed_ms);
  } else if (p.state == PhilosopherState::Hungry) {
    state_text = "◎ HUNGRY";
  } else if (p.state == PhilosopherState::HoldingFirstFork) {
    state_text = "◆ WAIT " + fork_name(p.second_fork);
  } else {
    state_text = "● EATING";
    display_ms = std::max(0, p.target_duration_ms - p.elapsed_ms);
  }

  canvas.put_text(x + 2, y + 1, state_text, label_style);
  const std::string timer = format_seconds(display_ms);
  canvas.put_text(x + w - 1 - static_cast<int>(timer.size()) - 1, y + 1, timer,
                  kDim);

  // Row 2: Forks held + progress bar or waiting cue
  const bool left_held =
      (p.left_fork == p.first_fork) ? p.holds_first : p.holds_second;
  const bool right_held =
      (p.right_fork == p.first_fork) ? p.holds_first : p.holds_second;

  const std::string lf = fork_name(p.left_fork) + (left_held ? "✓" : "·");
  const std::string rf = fork_name(p.right_fork) + (right_held ? "✓" : "·");

  const char* lf_style =
      left_held ? (p.state == PhilosopherState::Eating ? kBoldGreen : kBoldYellow)
                : kDim;
  const char* rf_style =
      right_held
          ? (p.state == PhilosopherState::Eating ? kBoldGreen : kBoldYellow)
          : kDim;

  canvas.put_text(x + 2, y + 2, lf, lf_style);
  canvas.put_text(x + 6, y + 2, rf, rf_style);

  if (p.state == PhilosopherState::Thinking ||
      p.state == PhilosopherState::Eating) {
    const std::string bar =
        "[" + progress_bar(p.elapsed_ms, p.target_duration_ms, 5) + "]";
    canvas.put_text(x + w - 9, y + 2, bar, label_style);
  } else if (p.state == PhilosopherState::Hungry) {
    canvas.put_text(x + w - 9, y + 2, "need " + fork_name(p.first_fork), kMagenta);
  } else {
    canvas.put_text(x + w - 9, y + 2, "need " + fork_name(p.second_fork),
                    kYellow);
  }

  // Bottom border: Lock order + meal counter (highlight reversed order with ★)
  std::string footer =
      " " + fork_name(p.first_fork) + "→" + fork_name(p.second_fork);
  if (p.reversed_order) {
    footer += "★";
  }
  footer += " #" + std::to_string(p.meals_eaten) + " ";
  canvas.put_text(x + 2, y + h - 1, footer,
                  p.reversed_order ? kBoldYellow : kDim);
}

void render_header(Canvas& canvas, const SimulationSnapshot& snap) {
  const int w = canvas.width();
  canvas.draw_box(0, 0, w, 3, kDim, true);

  canvas.put_text(2, 1, "DINING PHILOSOPHERS", kBoldWhite);
  canvas.put_text(22, 1, "· Resource Hierarchy (C++20)", kCyan);

  std::ostringstream stats;
  stats << "Eating: " << snap.active_eaters << "/" << kPhilosopherCount
        << "  Waiting: " << snap.hungry_or_waiting
        << "  Meals: " << snap.total_meals << "  [q] Quit";
  const std::string right_text = stats.str();
  const int rx = std::max(2, w - 2 - static_cast<int>(right_text.size()));
  if (rx > 52) {
    canvas.put_text(rx, 1, right_text, kWhite);
  } else if (w > 40) {
    canvas.put_text(w - 10, 1, "[q] Quit", kWhite);
  }
}

void render_footer(Canvas& canvas, const SimulationSnapshot& snap, int top_y) {
  const int w = canvas.width();
  const int h = canvas.height() - top_y;
  if (h < 3) {
    return;
  }
  canvas.draw_box(0, top_y, w, h, kDim, true);

  // Legend row
  int x = 2;
  const auto put_seg = [&](const std::string& s, const char* st) {
    if (x + static_cast<int>(split_utf8(s).size()) < w - 1) {
      canvas.put_text(x, top_y + 1, s, st);
      x += static_cast<int>(split_utf8(s).size());
    }
  };

  put_seg("States: ", kDim);
  put_seg("○ Think  ", kBoldCyan);
  put_seg("◎ Hungry  ", kBoldMagenta);
  put_seg("◆ 1 Fork  ", kBoldYellow);
  put_seg("● Eating   ", kBoldGreen);
  put_seg("│  Forks: ", kDim);
  put_seg("○ Free  ", kWhite);
  put_seg("◆ Held  ", kBoldYellow);
  put_seg("● In use", kBoldGreen);

  if (h >= 4) {
    const std::string rule =
        "★ Resource Hierarchy: lock min(Fi,Fj) first. "
        "Thomas Aquinas locks F1→F9 to break cycles.";
    canvas.put_text(2, top_y + 2,
                    fit_utf8(rule, static_cast<std::size_t>(std::max(0, w - 4))),
                    kYellow);
  }

  if (h >= 5) {
    const std::string latest =
        snap.recent_events.empty() ? "Simulation started..."
                                   : snap.recent_events.back();
    canvas.put_text(2, top_y + 3, "Event: ", kDim);
    canvas.put_text(
        9, top_y + 3,
        fit_utf8(latest, static_cast<std::size_t>(std::max(0, w - 11))),
        kWhite);
  }
}

void render_circular_table(Canvas& canvas, const SimulationSnapshot& snap) {
  const int w = canvas.width();
  const int h = canvas.height();
  const int header_h = 3;
  const int footer_h = 5;
  const int area_y = header_h;
  const int area_h = h - header_h - footer_h;

  render_header(canvas, snap);

  const int card_w = 20;
  const int card_h = 4;

  const double cx = static_cast<double>(w) / 2.0;
  const double cy = static_cast<double>(area_y) + static_cast<double>(area_h) / 2.0;

  double ry_p = std::clamp((static_cast<double>(area_h) - card_h - 1.0) / 2.0,
                           9.5, 15.0);
  double rx_p = std::clamp((static_cast<double>(w) - card_w - 4.0) / 2.0, 33.0,
                           48.0);
  // Keep ellipse visually balanced on ultra-wide terminals
  rx_p = std::min(rx_p, ry_p * 3.4);

  const double rx_table = rx_p * 0.56;
  const double ry_table = ry_p * 0.54;

  // Compute philosopher card centers first
  struct Point {
    double x;
    double y;
  };
  std::array<Point, kPhilosopherCount> phil_pos{};
  for (std::size_t i = 0; i < kPhilosopherCount; ++i) {
    const double angle =
        -kPi / 2.0 + (2.0 * kPi * static_cast<double>(i)) / kPhilosopherCount;
    phil_pos[i] = {cx + rx_p * std::cos(angle), cy + ry_p * std::sin(angle)};
  }

  // Draw dining table oval in center
  canvas.draw_table_ellipse(cx, cy, rx_table, ry_table, kDim);

  // Table center summary
  const int icx = static_cast<int>(std::lround(cx));
  const int icy = static_cast<int>(std::lround(cy));
  canvas.put_centered(icx, icy - 2, "DINING TABLE", kBoldWhite);
  canvas.put_centered(icx, icy - 1, "9 Philosophers · 9 Forks", kDim);
  canvas.put_centered(icx, icy,
                      "Eating: " + std::to_string(snap.active_eaters) +
                          "   Waiting: " + std::to_string(snap.hungry_or_waiting),
                      snap.active_eaters > 0 ? kBoldGreen : kYellow);
  canvas.put_centered(
      icx, icy + 1, "Meals served: " + std::to_string(snap.total_meals), kCyan);
  canvas.put_centered(icx, icy + 2, "Lock order: min(Fi, Fj) → max", kDim);

  // Compute fork positions and draw connectors for held forks
  std::array<Point, kPhilosopherCount> fork_pos{};
  for (std::size_t k = 0; k < kPhilosopherCount; ++k) {
    // Fork k sits between philosopher (k + 8) % 9 and philosopher k
    const double angle =
        -kPi / 2.0 +
        (2.0 * kPi * (static_cast<double>(k) - 0.5)) / kPhilosopherCount;
    double fx = cx + rx_table * 1.07 * std::cos(angle);
    double fy = cy + ry_table * 1.07 * std::sin(angle);

    const auto& fork = snap.forks[k];
    if (fork.owner_id >= 0 &&
        fork.owner_id < static_cast<int>(kPhilosopherCount)) {
      const auto& owner = phil_pos[static_cast<std::size_t>(fork.owner_id)];
      // Slide fork toward whoever holds it and draw a subtle ownership line
      const double pull = 0.26;
      const double drawn_x = fx + (owner.x - fx) * pull;
      const double drawn_y = fy + (owner.y - fy) * pull;
      const char* line_style = fork.owner_eating ? kGreen : kYellow;
      canvas.draw_line(static_cast<int>(std::lround(drawn_x)),
                       static_cast<int>(std::lround(drawn_y)),
                       static_cast<int>(std::lround(owner.x)),
                       static_cast<int>(std::lround(owner.y)), "·", line_style);
      fx = drawn_x;
      fy = drawn_y;
    }
    fork_pos[k] = {fx, fy};
  }

  // Draw philosopher cards (drawn over connectors for crisp edges)
  for (std::size_t i = 0; i < kPhilosopherCount; ++i) {
    const int left =
        std::clamp(static_cast<int>(std::lround(phil_pos[i].x)) - card_w / 2, 1,
                   std::max(1, w - card_w - 1));
    const int top =
        std::clamp(static_cast<int>(std::lround(phil_pos[i].y)) - card_h / 2,
                   area_y, std::max(area_y, area_y + area_h - card_h));
    draw_philosopher_card(canvas, left, top, card_w, card_h,
                          snap.philosophers[i]);
  }

  // Draw fork badges on top of table rim / lines so they stay legible
  for (std::size_t k = 0; k < kPhilosopherCount; ++k) {
    const auto& fork = snap.forks[k];
    std::string badge;
    const char* style = kWhite;
    if (fork.owner_id < 0) {
      badge = "○" + fork_name(k);
      style = kWhite;
    } else if (fork.owner_eating) {
      badge = "●" + fork_name(k);
      style = kBoldGreen;
    } else {
      badge = "◆" + fork_name(k);
      style = kBoldYellow;
    }
    canvas.put_centered(static_cast<int>(std::lround(fork_pos[k].x)),
                        static_cast<int>(std::lround(fork_pos[k].y)), badge,
                        style);
  }

  render_footer(canvas, snap, h - footer_h);
}

void render_compact(Canvas& canvas, const SimulationSnapshot& snap) {
  const int w = canvas.width();
  const int h = canvas.height();
  render_header(canvas, snap);

  int row = 3;
  if (row < h) {
    canvas.put_text(
        2, row++,
        fit_utf8("Compact view (resize terminal to >= 96x32 for circular table)",
                 static_cast<std::size_t>(std::max(0, w - 4))),
        kDim);
  }

  for (std::size_t i = 0; i < kPhilosopherCount && row < h - 4; ++i) {
    const auto& p = snap.philosophers[i];
    const char* st = state_label_style(p.state);

    std::string state_str;
    switch (p.state) {
      case PhilosopherState::Thinking:
        state_str = "○ THINK ";
        break;
      case PhilosopherState::Hungry:
        state_str = "◎ HUNGRY";
        break;
      case PhilosopherState::HoldingFirstFork:
        state_str = "◆ 1 FORK";
        break;
      case PhilosopherState::Eating:
        state_str = "● EATING";
        break;
    }

    std::ostringstream line;
    line << std::left << std::setw(16) << p.name << " " << state_str << "  "
         << fork_name(p.first_fork) << (p.holds_first ? "✓" : "·") << " "
         << fork_name(p.second_fork) << (p.holds_second ? "✓" : "·")
         << (p.reversed_order ? " ★" : "  ") << "  meals:" << p.meals_eaten;

    canvas.put_text(2, row++,
                    fit_utf8(line.str(),
                             static_cast<std::size_t>(std::max(0, w - 4))),
                    st);
  }

  if (row + 1 < h - 3) {
    ++row;
    int fx = 2;
    canvas.put_text(fx, row, "Forks: ", kDim);
    fx += 7;
    for (std::size_t k = 0; k < kPhilosopherCount && fx + 5 < w; ++k) {
      const auto& fork = snap.forks[k];
      const char* style =
          (fork.owner_id < 0)
              ? kWhite
              : (fork.owner_eating ? kBoldGreen : kBoldYellow);
      const std::string sym =
          (fork.owner_id < 0) ? "○" : (fork.owner_eating ? "●" : "◆");
      canvas.put_text(fx, row, sym + fork_name(k) + " ", style);
      fx += 4;
    }
  }

  const int footer_top = std::max(row + 1, h - 4);
  if (footer_top < h - 2) {
    render_footer(canvas, snap, footer_top);
  }
}

struct TerminalSize {
  int width = 120;
  int height = 38;
};

TerminalSize query_terminal_size() {
  winsize ws{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 &&
      ws.ws_row > 0) {
    return TerminalSize{ws.ws_col, ws.ws_row};
  }
  return TerminalSize{};
}

class TerminalSession {
 public:
  TerminalSession() {
    if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &orig_termios_) == 0) {
      has_termios_ = true;
      termios raw = orig_termios_;
      raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
      raw.c_cc[VMIN] = 0;
      raw.c_cc[VTIME] = 0;
      tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }

    // Enter alternate screen, hide cursor, clear screen
    const char* enter_seq = "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H";
    std::cout << enter_seq << std::flush;
    entered_alt_screen_ = true;
  }

  ~TerminalSession() { restore(); }

  void restore() {
    if (entered_alt_screen_) {
      const char* exit_seq = "\x1b[0m\x1b[?25h\x1b[?1049l";
      std::cout << exit_seq << std::flush;
      entered_alt_screen_ = false;
    }
    if (has_termios_) {
      tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios_);
      has_termios_ = false;
    }
  }

 private:
  termios orig_termios_{};
  bool has_termios_ = false;
  bool entered_alt_screen_ = false;
};

bool poll_quit_key(int timeout_ms) {
  if (!isatty(STDIN_FILENO)) {
    ::usleep(static_cast<useconds_t>(timeout_ms) * 1000U);
    return false;
  }
  pollfd pfd{};
  pfd.fd = STDIN_FILENO;
  pfd.events = POLLIN;
  const int ready = poll(&pfd, 1, timeout_ms);
  if (ready > 0 && (pfd.revents & POLLIN) != 0) {
    char ch = 0;
    while (read(STDIN_FILENO, &ch, 1) > 0) {
      if (ch == 'q' || ch == 'Q' || ch == 3 /* Ctrl+C */ || ch == 27 /* Esc */) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace

std::string render_frame(const SimulationSnapshot& snap, int width,
                         int height) {
  Canvas canvas(width, height);
  if (width >= 96 && height >= 32) {
    render_circular_table(canvas, snap);
  } else {
    render_compact(canvas, snap);
  }
  return canvas.serialize();
}

void run_tui(DiningSimulation& simulation,
             const std::function<bool()>& external_stop_requested) {
  TerminalSession session;

  while (!external_stop_requested() && !simulation.is_stopping()) {
    const auto sz = query_terminal_size();
    const auto snap = simulation.snapshot();
    const std::string frame = render_frame(snap, sz.width, sz.height);
    std::cout.write(frame.data(), static_cast<std::streamsize>(frame.size()));
    std::cout.flush();

    if (poll_quit_key(60)) {
      simulation.request_stop();
      break;
    }
  }
}

}  // namespace dining
