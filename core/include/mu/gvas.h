#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mu {
std::vector<uint8_t> XorBytes(std::span<const uint8_t> bytes);

// Header bytes kept verbatim from a game-written save (everything before the save class name),
// so engine and custom versions always match the game.
struct GvasHeader {
    std::vector<uint8_t> raw;
};

// A property this library does not model (maps, structs...), kept as its exact bytes (tag + value).
struct RawProp {
    std::vector<uint8_t> bytes;
    bool operator==(const RawProp&) const = default;
};

using PropValue = std::variant<bool, int32_t, float, double, std::string, std::vector<std::string>, std::vector<int32_t>,
                               std::vector<float>, std::vector<double>, RawProp>;

struct GvasDoc {
    GvasHeader header;
    std::string saveClass;
    std::vector<std::pair<std::string, PropValue>> props;
    const PropValue* Find(std::string_view name) const;
};

// Header of a save written by PAYDAY 3 itself (embedded), for files the game will load.
GvasHeader GameSaveHeader();

// Input is the file as stored on disk (XORed). nullopt if malformed.
std::optional<GvasDoc> ParseSave(std::span<const uint8_t> fileBytes);
// Output is ready to write to disk (XORed).
std::vector<uint8_t> WriteSave(const GvasDoc& doc);
}
