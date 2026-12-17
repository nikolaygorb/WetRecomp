#include "movie.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string_view>

#define STBI_ONLY_ZLIB
#define STBI_SUPPORT_ZLIB
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace wet::menu
{
  namespace
  {
    constexpr size_t kHeaderSize = 8;
    constexpr std::string_view kActions =
#include "options_bytecode.inc"
        ;

    uint32_t LittleEndian(const uint8_t *bytes, size_t width)
    {
      uint32_t value = 0;
      for (size_t index = 0; index < width; ++index)
        value |= uint32_t(bytes[index]) << (8 * index);
      return value;
    }

    void WriteWord(uint8_t *bytes, uint32_t value)
    {
      for (size_t index = 0; index < 4; ++index)
        bytes[index] = uint8_t(value >> (8 * index));
    }

    struct Tag
    {
      size_t header, body, size;
      uint32_t kind;
    };

    bool ReadTag(std::span<const uint8_t> bytes, size_t &cursor, Tag &tag)
    {
      if (cursor + 2 > bytes.size()) return false;
      const auto record = LittleEndian(bytes.data() + cursor, 2);
      tag = {cursor, cursor + 2, record & 63u, record >> 6};
      if (tag.size == 63)
      {
        if (tag.body + 4 > bytes.size()) return false;
        tag.size = LittleEndian(bytes.data() + tag.body, 4);
        tag.body += 4;
      }
      if (tag.size > bytes.size() - tag.body) return false;
      cursor = tag.body + tag.size;
      return true;
    }

    size_t NameRubi(std::vector<uint8_t> &movie, const Tag &screen)
    {
      constexpr uint8_t placement[] = {0x06, 0xCB, 0x00, 0x21, 0x00};
      constexpr char name[] = "wet_rubi_mc";
      const std::span<const uint8_t> sprite(movie.data(), screen.body + screen.size);
      size_t cursor = screen.body + 4;
      Tag tag{};
      while (ReadTag(sprite, cursor, tag) && tag.kind != 1)
      {
        if (tag.kind != 26 || tag.size != 10 ||
            std::memcmp(movie.data() + tag.body, placement, sizeof(placement)) != 0)
          continue;
        movie[tag.body] |= 0x20;
        movie[tag.header] = uint8_t((26 << 6) | (tag.size + sizeof(name)));
        WriteWord(movie.data() + screen.header + 2, uint32_t(screen.size + sizeof(name)));
        movie.insert(movie.begin() + cursor, std::begin(name), std::end(name));
        return sizeof(name);
      }
      return 0;
    }

    std::vector<uint8_t> DecodeActions()
    {
      constexpr std::string_view alphabet =
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      std::vector<uint8_t> actions;
      uint32_t bits = 0;
      unsigned queued = 0;
      for (const char digit : kActions)
      {
        if (digit == '=')
          break;
        const auto value = alphabet.find(digit);
        if (value == std::string_view::npos)
          return {};
        bits = (bits << 6) | uint32_t(value);
        queued += 6;
        if (queued >= 8)
          actions.push_back(uint8_t(bits >> (queued -= 8)));
      }
      return actions;
    }

    std::vector<uint8_t> EncodeMovie(std::vector<uint8_t> movie)
    {
      int encoded_size = 0;
      const std::unique_ptr<unsigned char, decltype(&std::free)> encoded(
          stbi_zlib_compress(movie.data() + kHeaderSize, int(movie.size() - kHeaderSize),
                             &encoded_size, 9),
          std::free);
      if (!encoded || encoded_size <= 0)
        return {};
      movie.resize(kHeaderSize);
      movie.insert(movie.end(), encoded.get(), encoded.get() + encoded_size);
      return movie;
    }
  }

  std::vector<uint8_t> PatchOptionsMovie(std::span<const uint8_t> compressed)
  {
    if (compressed.size() <= kHeaderSize || compressed.size() > kMaxMovieSize ||
        std::memcmp(compressed.data(), "CFX\x08", 4) != 0)
      return {};

    const auto declared = LittleEndian(compressed.data() + 4, 4);
    if (declared != 0x9ED88 && declared != 0x91C88)
      return {};

    std::vector<uint8_t> movie(kMaxMovieSize);
    std::copy_n(compressed.begin(), kHeaderSize, movie.begin());
    const auto inflated = stbi_zlib_decode_buffer(
        reinterpret_cast<char *>(movie.data() + kHeaderSize), int(movie.size() - kHeaderSize),
        reinterpret_cast<const char *>(compressed.data() + kHeaderSize),
        int(compressed.size() - kHeaderSize));
    if (inflated < 1 || size_t(inflated) + kHeaderSize < declared)
      return {};
    movie.resize(size_t(inflated) + kHeaderSize);

    constexpr char kFrontOptions[] = "_global\0screens\0Object\0COptionsScreen";
    constexpr char kPauseOptions[] = "_global\0screens\0Object\0CPauseOptionsScreen";
    const bool front_end = declared == 0x9ED88;
    const auto options_class = front_end ? std::span(kFrontOptions, sizeof(kFrontOptions))
                                         : std::span(kPauseOptions, sizeof(kPauseOptions));
    size_t cursor = kHeaderSize + (5 + 4 * (movie[kHeaderSize] >> 3) + 7) / 8 + 4;
    bool found_options = false;
    Tag main_screen{};
    Tag tag{};
    while (ReadTag(std::span(movie).first(declared), cursor, tag) && tag.kind != 0)
    {
      if (front_end && tag.kind == 39 && tag.body == tag.header + 6 && tag.size >= 4 &&
          LittleEndian(movie.data() + tag.body, 2) == 208)
        main_screen = tag;
      if (tag.kind == 59 && tag.size > options_class.size() + 7 &&
          movie[tag.body + 2] == 0x88 && movie[cursor - 1] == 0 &&
          std::memcmp(movie.data() + tag.body + 7, options_class.data(), options_class.size()) == 0)
        found_options = true;
      if (tag.kind == 1 && found_options)
      {
        const auto actions = DecodeActions();
        if (actions.empty()) return {};
        constexpr uint16_t kDoActionTag = (12 << 6) | 63;
        std::vector<uint8_t> action_tag(6);
        action_tag[0] = uint8_t(kDoActionTag);
        action_tag[1] = uint8_t(kDoActionTag >> 8);
        WriteWord(action_tag.data() + 2, uint32_t(actions.size() + 1));
        action_tag.insert(action_tag.end(), actions.begin(), actions.end());
        action_tag.push_back(0);
        movie.insert(movie.begin() + tag.header, action_tag.begin(), action_tag.end());
        const auto name_size = main_screen.size ? NameRubi(movie, main_screen) : 0;
        if (front_end && name_size == 0)
          return {};
        WriteWord(movie.data() + 4, uint32_t(declared + action_tag.size() + name_size));
        return EncodeMovie(std::move(movie));
      }
    }
    return {};
  }
}
