// Controller button icons from icon sets.
//
// Scaleform loads each button icon as a hud::SwfImage whose pixels sit in guest memory
// (image+32) as linear DXT5 blocks with every 16-bit word byte swapped, before the game
// builds its GPU texture from them. The stream image loader (82B9AC80, hooked at the end
// of this file) calls OnImageLoaded with each image. The Xbox icons are recognised there
// and, when wet_button_icons names an icon set, replaced in place:
//
//  * 32x32 button icons (menus, prompts) are found by the mean alpha of their blocks, which
//    is the same in every colour style (tan, black shadow, dim green).
//  * 64x64 ink-splat buttons (quick-time events, the Continue prompt) are found the same way
//    and told apart by their disc colour (A green, B red, X blue, Y orange).
//
// An icon set is a folder of PNG files under settings/button_icons (see the README there):
// "playstation" and "keyboard" ship with the game, anyone can add one for another
// controller. In a "controller" set the files are named after the controller button (A.png,
// LB.png, DpadUp.png ...); in a "keyboard" set after the key bound to the button (read from
// the keybind_* settings). The mod tints the white shapes with the colour style of the icon
// it replaces and encodes them to DXT5 here. A button with no file keeps its Xbox icon.
//
// It works with every renderer, unlike a texture pack. Only the means to recognise the Xbox
// icons are compiled in (glyphs.inc, qte.inc, made by tools/button_icons/generate.py), none
// of the game's art and none of the icons shown.
#include "generated/default/wetrecomp_pch.h"

#include "button_icons.h"
#include "dxt5_encode.h"
#include "utils.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/image_decode.h>

REXCVAR_DEFINE_STRING(wet_button_icons, "xbox", "Gameplay",
                      "Button icons shown by the game's menus and prompts: \"xbox\" (the game's own) or the "
                      "name of an icon set folder under wet_button_icons_dir (\"playstation\", \"keyboard\", "
                      "your own). Applies to icons loaded after the change.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(wet_button_icons_color_a, "", "Gameplay",
                      "Colour (#RRGGBB) of the symbol or label on the A button's large QTE prompt; empty = the "
                      "icon set's own (qte_color_a in its set.toml)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(wet_button_icons_color_b, "", "Gameplay",
                      "Colour (#RRGGBB) of the B button's large QTE prompt; empty = the icon set's own")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(wet_button_icons_color_x, "", "Gameplay",
                      "Colour (#RRGGBB) of the X button's large QTE prompt; empty = the icon set's own")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(wet_button_icons_color_y, "", "Gameplay",
                      "Colour (#RRGGBB) of the Y button's large QTE prompt; empty = the icon set's own")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(wet_button_icons_dir, "settings/button_icons", "Gameplay",
                      "Folder (relative to the game folder, which holds settings/) with the icon sets, see "
                      "settings/button_icons/README.md");
REXCVAR_DEFINE_STRING(wet_button_icons_dump_dir, "", "Debug",
                      "Folder to write the raw pixels of every 32x32 and 64x64 DXT5 Scaleform image the game "
                      "loads to, as <FNV-1a 64 hash>.bin: the input of tools/button_icons/generate.py");
REXCVAR_DEFINE_BOOL(wet_button_icons_log, false, "Debug",
                    "Log the button icons replaced, and a fingerprint of the 32x32 DXT5 images that are not "
                    "known button icons");

namespace
{
  constexpr uint32_t kFormatDxt5 = 0x0C;
  constexpr uint32_t kBlocks = 64; // 8x8 blocks of 4x4 pixels

  // The controller button an icon stands for.
  enum class Button : uint8_t
  {
    kA, kB, kX, kY, kLB, kRB, kLT, kRT, kStart, kBack, kDpadUp, kDpadDown, kDpadLeft, kDpadRight,
    kDpad, kDpadLeftRight, kDpadUpDown,
  };

  // The file name of a button's icon in a controller set.
  const char *ButtonFile(Button button)
  {
    static constexpr const char *names[] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Start", "Back",
                                            "DpadUp", "DpadDown", "DpadLeft", "DpadRight", "Dpad",
                                            "DpadLeftRight", "DpadUpDown"};
    return names[size_t(button)];
  }

  // How an original icon is recognised.
  struct Glyph
  {
    uint8_t grid[kBlocks]; // mean alpha of each block of the original icon
    Button button;
    uint64_t solid;        // blocks that are mostly opaque in the original: they give the style's colour
    bool painted = false;  // the letter is painted on a solid disc, alpha alone doesn't tell which it is:
    uint8_t luma[kBlocks] = {}; // the mean brightness of the blocks must match too
  };

  constexpr Glyph kGlyphs[] = {
#include "glyphs.inc"
  };

  // The QTE prompts (64x64, 256 blocks): the grid of block mean alphas of the originals.
  namespace qte
  {
#include "qte.inc"
    constexpr uint32_t kSize = 64, kBlocks = 256, kBlocksPerRow = 16;
  }

  uint64_t Fnv(uint64_t hash, uint8_t byte) { return (hash ^ byte) * 0x100000001B3ull; }
}

namespace
{
  // "#RRGGBB" (or "RRGGBB") to 0xRRGGBB; false if it is not a colour.
  bool ParseColor(const std::string &text, uint32_t &rgb)
  {
    std::string_view digits = text;
    if (!digits.empty() && digits.front() == '#')
      digits.remove_prefix(1);
    if (digits.size() != 6)
      return false;
    uint32_t value = 0;
    for (const char c : digits)
    {
      value <<= 4;
      if (c >= '0' && c <= '9') value |= uint32_t(c - '0');
      else if (c >= 'a' && c <= 'f') value |= uint32_t(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') value |= uint32_t(c - 'A' + 10);
      else return false;
    }
    rgb = value;
    return true;
  }

  // Mean decoded alpha of the block at `block` (DXT5 alpha half; guest 16-bit words are
  // byte swapped, so byte k of the standard layout sits at k ^ 1).
  uint32_t BlockMeanAlpha(uint8_t *base, uint32_t block)
  {
    const auto byte = [&](uint32_t k) { return uint32_t(REX_LOAD_U8(block + (k ^ 1))); };
    const uint32_t a0 = byte(0), a1 = byte(1);
    uint32_t palette[8] = {a0, a1};
    for (uint32_t k = 1; k < 7; ++k)
      palette[k + 1] = a0 > a1 ? ((7 - k) * a0 + k * a1) / 7
                               : (k <= 4 ? ((5 - k) * a0 + k * a1) / 5 : (k == 5 ? 0 : 255));
    uint64_t bits = 0;
    for (uint32_t k = 0; k < 6; ++k)
      bits |= uint64_t(byte(2 + k)) << (8 * k);
    uint32_t sum = 0;
    for (uint32_t n = 0; n < 16; ++n)
      sum += palette[bits >> (3 * n) & 7];
    return sum / 16;
  }

  // The disc colour of an original QTE button (the brighter endpoint of four blocks on
  // the disc's rim) as a cross (A, green), circle (B, red), square (X, blue) or
  // triangle (Y, orange) index; -1 if it is none of them.
  int ClassifyQte(uint8_t *base, uint32_t pixels)
  {
    float rgb[3] = {};
    constexpr uint32_t samples[4][2] = {{5, 8}, {10, 8}, {8, 5}, {8, 10}};
    for (const auto &sample : samples)
    {
      const uint32_t block = pixels + (sample[1] * qte::kBlocksPerRow + sample[0]) * 16;
      float best[3] = {}, best_max = -1;
      for (uint32_t endpoint = 0; endpoint < 2; ++endpoint)
      {
        const uint32_t v = REX_LOAD_U16(block + 8 + endpoint * 2);
        const float c[3] = {float(v >> 11 & 31) / 31, float(v >> 5 & 63) / 63, float(v & 31) / 31};
        const float m = std::max({c[0], c[1], c[2]});
        if (m > best_max)
          std::copy(c, c + 3, best), best_max = m;
      }
      for (int i = 0; i < 3; ++i)
        rgb[i] += best[i] / 4;
    }
    const float high = std::max({rgb[0], rgb[1], rgb[2]}), low = std::min({rgb[0], rgb[1], rgb[2]});
    if (high < 0.5f || (high - low) / high < 0.3f)
      return -1;
    float hue;
    if (high == rgb[0]) hue = 60 * (rgb[1] - rgb[2]) / (high - low);
    else if (high == rgb[1]) hue = 60 * (2 + (rgb[2] - rgb[0]) / (high - low));
    else hue = 60 * (4 + (rgb[0] - rgb[1]) / (high - low));
    if (hue < 0) hue += 360;
    if (hue < 15 || hue >= 335) return 1; // circle: red B
    if (hue < 60) return 3;               // triangle: orange Y
    if (hue < 170) return 0;              // cross: green A
    if (hue >= 190 && hue < 270) return 2; // square: blue X
    return -1;
  }

  // Which button (A 0, B 1, X 2, Y 3) an original 64x64 QTE image is; -1 if it is not one.
  int MatchQte(uint8_t *base, uint32_t pixels)
  {
    uint32_t difference = 0;
    for (uint32_t b = 0; b < qte::kBlocks; ++b)
    {
      const int d = int(BlockMeanAlpha(base, pixels + b * 16)) - int(qte::kQteGrid[b]);
      if (std::abs(d) > 80)
        return -1;
      difference += uint32_t(std::abs(d));
    }
    if (difference / qte::kBlocks > 8)
      return -1;
    return ClassifyQte(base, pixels);
  }
}

namespace
{
  // Byte k of a DXT block as the DDS layout has it: guest memory has every 16-bit word swapped.
  uint8_t DdsByte(uint8_t *base, uint32_t block, uint32_t k) { return REX_LOAD_U8(block + (k ^ 1)); }

  // The 16 pixels (row by row, RGBA) of the DXT5 block at `block`.
  void DecodeBlock(uint8_t *base, uint32_t block, int (&rgba)[16][4])
  {
    const int a0 = DdsByte(base, block, 0), a1 = DdsByte(base, block, 1);
    int alpha[8] = {a0, a1};
    if (a0 > a1)
      for (int k = 1; k < 7; ++k)
        alpha[k + 1] = ((7 - k) * a0 + k * a1) / 7;
    else
    {
      for (int k = 1; k < 5; ++k)
        alpha[k + 1] = ((5 - k) * a0 + k * a1) / 5;
      alpha[6] = 0, alpha[7] = 255;
    }
    uint64_t alpha_bits = 0;
    for (uint32_t i = 0; i < 6; ++i)
      alpha_bits |= uint64_t(DdsByte(base, block, 2 + i)) << (8 * i);
    int colors[4][3];
    for (int e = 0; e < 2; ++e)
    {
      const uint32_t v = REX_LOAD_U16(block + 8 + e * 2);
      colors[e][0] = (v >> 11 & 31) * 255 / 31;
      colors[e][1] = (v >> 5 & 63) * 255 / 63;
      colors[e][2] = (v & 31) * 255 / 31;
    }
    for (int c = 0; c < 3; ++c)
    {
      colors[2][c] = (2 * colors[0][c] + colors[1][c]) / 3;
      colors[3][c] = (colors[0][c] + 2 * colors[1][c]) / 3;
    }
    uint32_t color_bits = 0;
    for (uint32_t i = 0; i < 4; ++i)
      color_bits |= uint32_t(DdsByte(base, block, 12 + i)) << (8 * i);
    for (uint32_t p = 0; p < 16; ++p)
    {
      std::copy_n(colors[color_bits >> (2 * p) & 3], 3, rgba[p]);
      rgba[p][3] = alpha[alpha_bits >> (3 * p) & 7];
    }
  }

  // Whether the blocks' mean brightness (weighted by alpha) is that of the painted original.
  bool MatchLuma(uint8_t *base, uint32_t pixels, const Glyph &glyph)
  {
    uint32_t difference = 0;
    for (uint32_t b = 0; b < kBlocks; ++b)
    {
      int rgba[16][4], sum = 0;
      DecodeBlock(base, pixels + b * 16, rgba);
      for (const auto &p : rgba)
        sum += (3 * p[0] + 6 * p[1] + p[2]) / 10 * p[3] / 255;
      difference += uint32_t(std::abs(sum / 16 - int(glyph.luma[b])));
    }
    return difference <= 3 * kBlocks;
  }

  // The glyph whose original icon this image is: the smallest mean difference between the
  // blocks' mean alpha, if it is close enough. Colour styles and recompressions of one icon
  // differ by a few levels; different icons by a lot more.
  const Glyph *Find(uint8_t *base, uint32_t pixels, const uint8_t (&means)[kBlocks])
  {
    const Glyph *best = nullptr;
    uint32_t best_difference = 3 * kBlocks + 1;
    for (const Glyph &glyph : kGlyphs)
    {
      uint32_t difference = 0;
      for (uint32_t b = 0; b < kBlocks && difference < best_difference; ++b)
        difference += uint32_t(std::abs(int(means[b]) - int(glyph.grid[b])));
      if (difference < best_difference && (!glyph.painted || MatchLuma(base, pixels, glyph)))
        best = &glyph, best_difference = difference;
    }
    return best;
  }

  // The icon style's colour (tan, black, green) as RGB565: the mean colour of the opaque pixels
  // of the blocks in the mask. (The colour endpoints alone mislead in thin line art, where one
  // of them belongs to transparent pixels.)
  bool StyleColor(uint8_t *base, uint32_t pixels, uint64_t solid, uint16_t &out)
  {
    uint32_t sum[3] = {}, count = 0;
    for (uint32_t b = 0; b < kBlocks; ++b)
    {
      if (!(solid >> b & 1))
        continue;
      int rgba[16][4];
      DecodeBlock(base, pixels + b * 16, rgba);
      for (const auto &p : rgba)
      {
        if (p[3] < 160)
          continue;
        sum[0] += p[0], sum[1] += p[1], sum[2] += p[2];
        ++count;
      }
    }
    if (!count)
      return false;
    const uint32_t r = (sum[0] / count * 31 + 127) / 255, g = (sum[1] / count * 63 + 127) / 255,
                   bl = (sum[2] / count * 31 + 127) / 255;
    out = uint16_t(r << 11 | g << 5 | bl);
    return true;
  }

  uint64_t HashImage(uint8_t *base, uint32_t pixels, uint32_t size)
  {
    uint64_t hash = 0xCBF29CE484222325ull;
    for (uint32_t i = 0; i < size; ++i)
      hash = Fnv(hash, REX_LOAD_U8(pixels + i));
    return hash;
  }

  // Writes the image's pixels, as they sit in guest memory, to <dir>/<hash>.bin.
  void Dump(uint8_t *base, const std::string &dir, uint32_t pixels, uint32_t size, uint64_t hash)
  {
    char name[40];
    std::snprintf(name, sizeof(name), "/%016llx.bin", static_cast<unsigned long long>(hash));
    if (FILE *out = std::fopen((dir + name).c_str(), "wb"))
    {
      std::fwrite(REX_RAW_ADDR(pixels), 1, size, out);
      std::fclose(out);
    }
  }
}

namespace
{
  // ---- icon sets

  struct Png
  {
    std::vector<uint8_t> rgba; // size x size, straight alpha; empty if the file is missing
  };

  struct IconSet
  {
    bool found = false;
    bool keyboard = false;      // files are named after the bound keys, not the buttons
    std::string qte_color[4];   // symbol colours of the splat prompts (A, B, X, Y), "#RRGGBB"
  };

  std::mutex cache_mutex;
  std::unordered_map<std::string, Png> png_cache;
  std::unordered_map<std::string, IconSet> set_cache;
  std::unordered_map<std::string, bool> warned;
  std::unordered_set<uint64_t> written; // hashes of the images made here

  void WarnOnce(const std::string &what)
  {
    {
      std::lock_guard lock(cache_mutex);
      if (!warned.emplace(what, true).second)
        return;
    }
    REXLOG_WARN("WET icons: {}", what);
  }

  bool SafeName(const std::string &name)
  {
    return !name.empty() && name.find_first_of("/\\:") == std::string::npos && name.find("..") == std::string::npos;
  }

  // Relative folders start where the game finds settings/ (next to the executable in a
  // release, the repo root in a build tree).
  std::filesystem::path IconRoot()
  {
    std::filesystem::path root = std::string(REXCVAR_GET(wet_button_icons_dir));
    if (root.is_relative())
      root = utils::RepoRoot() / root;
    return root;
  }

  // set.toml: `key = "value"` lines; type and qte_color_a ... qte_color_y.
  const IconSet &GetSet(const std::string &name)
  {
    std::lock_guard lock(cache_mutex);
    if (auto it = set_cache.find(name); it != set_cache.end())
      return it->second;
    IconSet &set = set_cache[name];
    if (!SafeName(name))
      return set;
    std::ifstream file(IconRoot() / name / "set.toml");
    if (!file)
    {
      std::error_code error;
      set.found = std::filesystem::is_directory(IconRoot() / name, error);
      return set;
    }
    set.found = true;
    std::string line;
    while (std::getline(file, line))
    {
      const size_t eq = line.find('=');
      if (eq == std::string::npos || line.find('#') < eq)
        continue;
      const auto trim = [](std::string text)
      {
        const size_t first = text.find_first_not_of(" \t\r"), last = text.find_last_not_of(" \t\r");
        return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
      };
      const std::string key = trim(line.substr(0, eq));
      std::string value = trim(line.substr(eq + 1));
      if (!value.empty() && value.front() == '"')
        value = value.substr(1, value.find('"', 1) == std::string::npos ? std::string::npos : value.find('"', 1) - 1);
      else if (const size_t hash = value.find('#'); hash != std::string::npos)
        value = trim(value.substr(0, hash));
      if (key == "type")
        set.keyboard = value == "keyboard";
      for (int i = 0; i < 4; ++i)
        if (key == std::string("qte_color_") + "abxy"[i])
          set.qte_color[i] = value;
    }
    return set;
  }

  // set/<subdir>/<name>.png as size x size RGBA; null if there is no such file.
  const Png *LoadPng(const std::string &set, const std::string &subdir, const std::string &name, uint32_t size)
  {
    if (!SafeName(name))
      return nullptr;
    const std::string key = set + "/" + subdir + "/" + name + "/" + std::to_string(size);
    std::filesystem::path path;
    bool bad_size = false;
    const Png *result = nullptr;
    {
      std::lock_guard lock(cache_mutex);
      if (auto it = png_cache.find(key); it != png_cache.end())
        return it->second.rgba.empty() ? nullptr : &it->second;
      Png &png = png_cache[key];
      path = IconRoot() / set / subdir / (name + ".png");
      std::ifstream file(path, std::ios::binary);
      if (!file)
        return nullptr;
      const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
      int width = 0, height = 0;
      std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(data.data(), data.size(), width, height);
      if (rgba.empty() || uint32_t(width) != size || uint32_t(height) != size)
        bad_size = true;
      else
        png.rgba = std::move(rgba), result = &png;
    }
    if (bad_size)
      WarnOnce(rex::path_to_utf8(path) + " is not a " + std::to_string(size) + "x" + std::to_string(size) + " PNG");
    return result;
  }

  // The keybind_* setting of the keyboard binding of a controller button (null: none).
  const char *BindingName(Button button)
  {
    switch (button)
    {
      case Button::kA: return "keybind_a";
      case Button::kB: return "keybind_b";
      case Button::kX: return "keybind_x";
      case Button::kY: return "keybind_y";
      case Button::kLB: return "keybind_left_shoulder";
      case Button::kRB: return "keybind_right_shoulder";
      case Button::kLT: return "keybind_left_trigger";
      case Button::kRT: return "keybind_right_trigger";
      case Button::kStart: return "keybind_start";
      case Button::kBack: return "keybind_back";
      case Button::kDpadUp: return "keybind_dpad_up";
      case Button::kDpadDown: return "keybind_dpad_down";
      case Button::kDpadLeft: return "keybind_dpad_left";
      case Button::kDpadRight: return "keybind_dpad_right";
      default: return nullptr;
    }
  }

  // The file names to try for a button, best first: in a controller set the button's own;
  // in a keyboard set the keys of its binding, each as written ("Shift+Up") and then by its
  // last key ("Up"). `what` describes the request for warnings.
  std::vector<std::string> IconNames(const IconSet &set, Button button, std::string &what)
  {
    std::vector<std::string> names;
    if (!set.keyboard)
    {
      what = ButtonFile(button);
      names.push_back(what);
      return names;
    }
    const char *setting = BindingName(button);
    if (!setting)
      return names;
    const std::string binding = rex::cvar::GetFlagByName(setting);
    what = std::string(setting) + " = \"" + binding + "\"";
    size_t start = 0;
    while (start <= binding.size())
    {
      size_t end = binding.find(',', start);
      if (end == std::string::npos)
        end = binding.size();
      size_t first = start, last = end;
      while (first < last && binding[first] == ' ') ++first;
      while (last > first && binding[last - 1] == ' ') --last;
      const std::string token = binding.substr(first, last - first);
      if (!token.empty())
      {
        names.push_back(token);
        // "Ctrl+" is accepted for "Control+" in a combination; the files say Control.
        std::string control = token;
        for (size_t at = control.find("Ctrl+"); at != std::string::npos; at = control.find("Ctrl+", at + 5))
          if (at == 0 || control[at - 1] == '+')
            control.replace(at, 4, "Control");
        if (control != token)
          names.push_back(control);
        const size_t plus = token.rfind('+');
        if (plus != std::string::npos && plus + 1 < token.size())
          names.push_back(token.substr(plus + 1));
      }
      start = end + 1;
    }
    return names;
  }

  // The icon of a button in the set (the first name that has a file); `found` gets its name.
  const Png *FindIcon(const std::string &set_name, const IconSet &set, Button button, const std::string &subdir,
                      uint32_t size, std::string &found)
  {
    std::string what;
    for (const std::string &name : IconNames(set, button, what))
      if (const Png *png = LoadPng(set_name, subdir, name, size))
      {
        found = name;
        return png;
      }
    // A controller set may leave buttons out (they keep the Xbox icon): that is only worth a
    // line when asked for. A key without an icon in a keyboard set is.
    if (!what.empty() && (set.keyboard || REXCVAR_GET(wet_button_icons_log)))
      WarnOnce("no " + std::to_string(size) + "x" + std::to_string(size) + " icon in \"" + set_name + "\" for " + what);
    return nullptr;
  }

  // Writes size x size RGBA pixels as the image's DXT5 blocks (guest byte order).
  void WriteImage(uint8_t *base, uint32_t pixels, uint32_t size, const std::vector<uint8_t> &rgba)
  {
    const uint32_t blocks_per_row = size / 4;
    for (uint32_t by = 0; by < blocks_per_row; ++by)
      for (uint32_t bx = 0; bx < blocks_per_row; ++bx)
      {
        uint8_t block_pixels[16][4];
        for (uint32_t i = 0; i < 16; ++i)
          std::memcpy(block_pixels[i], &rgba[((by * 4 + i / 4) * size + bx * 4 + i % 4) * 4], 4);
        uint8_t encoded[16];
        wet::button_icons::EncodeDxt5Block(block_pixels, encoded);
        const uint32_t address = pixels + (by * blocks_per_row + bx) * 16;
        for (uint32_t k = 0; k < 16; ++k)
          REX_STORE_U8(address + (k ^ 1), encoded[k]);
      }
    const uint64_t hash = HashImage(base, pixels, size * size);
    std::lock_guard lock(cache_mutex);
    written.insert(hash);
  }

  // The set's icon for the button as a 32x32 image in the colour style of the original.
  bool ReplaceSmall(uint8_t *base, uint32_t pixels, const std::string &set_name, const IconSet &set,
                    const Glyph &glyph)
  {
    std::string found;
    const Png *icon = FindIcon(set_name, set, glyph.button, "", 32, found);
    if (!icon)
      return false;
    uint16_t style = 0;
    if (!StyleColor(base, pixels, glyph.solid, style))
      return false;
    const int color[3] = {(style >> 11 & 31) * 255 / 31, (style >> 5 & 63) * 255 / 63, (style & 31) * 255 / 31};
    std::vector<uint8_t> rgba(32 * 32 * 4);
    for (uint32_t i = 0; i < 32 * 32; ++i)
    {
      const uint8_t *in = &icon->rgba[i * 4];
      for (int c = 0; c < 3; ++c)
        rgba[i * 4 + c] = uint8_t(color[c] * in[c] / 255);
      rgba[i * 4 + 3] = in[3];
    }
    WriteImage(base, pixels, 32, rgba);
    return true;
  }

  // The colour of the symbol or label on a splat prompt: the setting, else the set's own,
  // else the Xbox button colour.
  uint32_t QteColor(const IconSet &set, int symbol)
  {
    const std::string settings[4] = {REXCVAR_GET(wet_button_icons_color_a), REXCVAR_GET(wet_button_icons_color_b),
                                     REXCVAR_GET(wet_button_icons_color_x), REXCVAR_GET(wet_button_icons_color_y)};
    static constexpr const char *xbox[4] = {"#B4D277", "#A24849", "#4566CB", "#EA8618"};
    uint32_t rgb = 0;
    for (const std::string &text : {settings[symbol], set.qte_color[symbol], std::string(xbox[symbol])})
      if (ParseColor(text, rgb))
        return rgb;
    return 0xFFFFFF;
  }

  // The set's icon as a label on a splat prompt (the set's base, or the label's own), in the
  // button's colour.
  bool ReplaceQte(uint8_t *base, uint32_t pixels, const std::string &set_name, const IconSet &set, int symbol)
  {
    static constexpr Button buttons[4] = {Button::kA, Button::kB, Button::kX, Button::kY};
    std::string key;
    const Png *label = FindIcon(set_name, set, buttons[symbol], "qte", 64, key);
    if (!label)
      return false;
    const Png *splat = LoadPng(set_name, "qte", key + ".base", 64);
    if (!splat)
      splat = LoadPng(set_name, "qte", "base", 64);
    if (!splat)
    {
      WarnOnce("no qte/base.png in \"" + set_name + "\"");
      return false;
    }
    const uint32_t tint = QteColor(set, symbol);
    const int color[3] = {int(tint >> 16 & 255), int(tint >> 8 & 255), int(tint & 255)};
    std::vector<uint8_t> rgba(splat->rgba);
    for (uint32_t i = 0; i < 64 * 64; ++i)
    {
      const int a = label->rgba[i * 4 + 3];
      for (int c = 0; c < 3; ++c)
        rgba[i * 4 + c] = uint8_t((rgba[i * 4 + c] * (255 - a) + color[c] * label->rgba[i * 4 + c] / 255 * a) / 255);
    }
    WriteImage(base, pixels, 64, rgba);
    return true;
  }
}

namespace
{
  // Set during static initialisation, so it must not have a constructor of its own.
  constinit wet::button_icons::ImageLoadedObserver image_observer = nullptr;
}

namespace wet::button_icons
{
  void SetImageLoadedObserver(ImageLoadedObserver observer) { image_observer = observer; }

  void OnImageLoaded(uint32_t image)
  {
    const bool log = REXCVAR_GET(wet_button_icons_log);
    const std::string set_name = REXCVAR_GET(wet_button_icons);
    const bool active = !set_name.empty() && set_name != "xbox";
    const std::string dump_dir = REXCVAR_GET(wet_button_icons_dump_dir);
    if (!image || !(log || active || !dump_dir.empty()))
      return;
    uint8_t *base = rex::Runtime::instance()->virtual_membase();
    // A DXT5 image with its base level only.
    if (REX_LOAD_U32(image + 16) != kFormatDxt5)
      return;
    const uint32_t width = REX_LOAD_U32(image + 20), height = REX_LOAD_U32(image + 24);
    const uint32_t pixels = REX_LOAD_U32(image + 32);
    if (pixels < 0x10000 || width != height || REX_LOAD_U32(image + 36) != width * height)
      return;
    if (width != 32 && width != qte::kSize)
      return;
    // The game loads the same pixels more than once. Those replaced before are left alone: a
    // set's icon may look like another Xbox button (A and B swapped, say).
    const uint64_t hash = HashImage(base, pixels, width * height);
    {
      std::lock_guard lock(cache_mutex);
      if (written.contains(hash))
        return;
    }
    if (!dump_dir.empty())
      Dump(base, dump_dir, pixels, width * height, hash);

    const IconSet *set = nullptr;
    if (active)
    {
      set = &GetSet(set_name);
      if (!set->found)
      {
        WarnOnce("there is no icon set \"" + set_name + "\" in " + rex::path_to_utf8(IconRoot()));
        set = nullptr;
      }
    }

    if (width == qte::kSize)
    {
      if (!set)
        return;
      const int symbol = MatchQte(base, pixels);
      if (symbol >= 0 && ReplaceQte(base, pixels, set_name, *set, symbol) && log)
        REXLOG_INFO("WET icons: replaced a QTE button, image {:08X}", image);
      return;
    }

    uint8_t means[kBlocks];
    for (uint32_t block = 0; block < kBlocks; ++block)
      means[block] = uint8_t(BlockMeanAlpha(base, pixels + block * 16));
    const Glyph *glyph = Find(base, pixels, means);
    if (!glyph)
    {
      if (log)
      {
        uint64_t fingerprint = 0xCBF29CE484222325ull;
        for (const uint8_t mean : means)
          fingerprint = Fnv(fingerprint, mean);
        REXLOG_INFO("WET icons: unknown 32x32 DXT5 image {:08X}, alpha fingerprint {:016X}", image,
                    fingerprint);
      }
      return;
    }
    if (set && ReplaceSmall(base, pixels, set_name, *set, *glyph) && log)
      REXLOG_INFO("WET icons: replaced {}{}, image {:08X}, was {:016x}", ButtonFile(glyph->button),
                  glyph->painted ? " (painted)" : "", image, hash);
  }
}

// Every Scaleform image the game loads from a stream comes back from here.
REX_EXTERN(__imp__sub_82B9AC80);

REX_HOOK_RAW(sub_82B9AC80)
{
  const uint32_t stream = ctx.r3.u32;
  __imp__sub_82B9AC80(ctx, base);
  const uint32_t image = ctx.r3.u32;
  wet::button_icons::OnImageLoaded(image);
  if (image_observer)
    image_observer(base, stream, image);
}
