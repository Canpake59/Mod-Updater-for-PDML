#include <doctest/doctest.h>
#include <mu/gvas.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
std::vector<uint8_t> ReadFile(const char* name) {
    std::ifstream in(std::filesystem::path(MU_TEST_DATA) / "gvas" / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

mu::GvasDoc OurDoc() {
    auto base = mu::ParseSave(ReadFile("pdml_empty.sav"));
    REQUIRE(base);
    mu::GvasDoc d;
    d.header = base->header;
    d.saveClass = "/ModUpdater/SaveGame_Test.SaveGame_Test_C";
    d.props = {{"S", std::string("héllo 世界")}, {"B", true}, {"BF", false}, {"I", int32_t{42}}, {"F", 0.5f},
               {"SA", std::vector<std::string>{"a", "b"}}, {"IA", std::vector<int32_t>{1, 2}},
               {"FA", std::vector<float>{0.5f}}, {"D", 0.25}, {"DA", std::vector<double>{0.5, 1.0}},
               {"Empty", std::vector<std::string>{}}};
    return d;
}
}  // namespace

TEST_CASE("xor_inverts_bytes") {
    std::vector<uint8_t> in{0x47, 0x00, 0xFF};
    CHECK(mu::XorBytes(in) == std::vector<uint8_t>{0xB8, 0xFF, 0x00});
}

TEST_CASE("parses_pdml_settings_save") {
    auto d = mu::ParseSave(ReadFile("pdml_empty.sav"));
    REQUIRE(d);
    CHECK(d->saveClass == "/PDML/Blueprints/SaveGame/SaveGame_PDML_Settings.SaveGame_PDML_Settings_C");
    CHECK(d->props.empty());
    CHECK(d->header.raw.size() > 100);
}

TEST_CASE("parses_save_with_unmodelled_props") {
    auto d = mu::ParseSave(ReadFile("pdml_firetypes.sav"));
    REQUIRE(d);
    REQUIRE(!d->props.empty());
    CHECK(d->props[0].first == "PrimaryKeybindMap");
    CHECK(std::holds_alternative<mu::RawProp>(d->props[0].second));
}

TEST_CASE("write_reproduces_game_bytes") {
    for (const char* f : {"pdml_empty.sav", "pdml_firetypes.sav"}) {
        auto bytes = ReadFile(f);
        auto d = mu::ParseSave(bytes);
        REQUIRE(d);
        CHECK_MESSAGE(mu::WriteSave(*d) == bytes, f);
    }
}

TEST_CASE("our_props_roundtrip") {
    auto d = OurDoc();
    auto back = mu::ParseSave(mu::WriteSave(d));
    REQUIRE(back);
    CHECK(back->saveClass == d.saveClass);
    CHECK(back->header.raw == d.header.raw);
    REQUIRE(back->props.size() == d.props.size());
    for (size_t i = 0; i < d.props.size(); ++i) {
        CHECK(back->props[i].first == d.props[i].first);
        CHECK(back->props[i].second == d.props[i].second);
    }
    CHECK(std::get<std::string>(*back->Find("S")) == "héllo 世界");
    CHECK(back->Find("missing") == nullptr);
}

TEST_CASE("fstring_utf16_roundtrip") {
    auto d = OurDoc();
    d.props = {{"S", std::string("Ünïcødé 🎉 更新")}, {"A", std::string("plain ascii")}};
    auto bytes = mu::XorBytes(mu::WriteSave(d));
    // ASCII strings are stored as 8-bit, others as UTF-16 (negative length), like the engine does.
    auto plain = std::string("plain ascii");
    CHECK(std::search(bytes.begin(), bytes.end(), plain.begin(), plain.end()) != bytes.end());
    auto back = mu::ParseSave(mu::WriteSave(d));
    REQUIRE(back);
    CHECK(std::get<std::string>(*back->Find("S")) == "Ünïcødé 🎉 更新");
}

TEST_CASE("bool_tag_matches_engine_layout") {
    // Engine layout seen in game saves: name, "BoolProperty", 0 type params, size 0, flags (0x10 = true), no value.
    auto d = OurDoc();
    d.props = {{"bX", true}};
    auto bytes = mu::XorBytes(mu::WriteSave(d));
    const uint8_t expected[] = {3, 0, 0, 0, 'b', 'X', 0, 13, 0, 0, 0, 'B', 'o', 'o', 'l', 'P', 'r', 'o', 'p', 'e', 'r', 't', 'y', 0,
                                0, 0, 0, 0, 0, 0, 0, 0, 0x10, 5, 0, 0, 0, 'N', 'o', 'n', 'e', 0};
    CHECK(std::search(bytes.begin(), bytes.end(), std::begin(expected), std::end(expected)) != bytes.end());
}

TEST_CASE("truncated_file_is_nullopt") {
    auto bytes = ReadFile("pdml_firetypes.sav");
    bytes.resize(bytes.size() / 2);
    CHECK_FALSE(mu::ParseSave(bytes).has_value());
    CHECK_FALSE(mu::ParseSave(std::vector<uint8_t>{1, 2, 3}).has_value());
}

TEST_CASE("parses_spike_game_save") {
    // Written by PAYDAY 3 itself (the spike mod loaded spike_agent.sav and saved it again).
    auto d = mu::ParseSave(ReadFile("spike_game_echo.sav"));
    REQUIRE(d);
    CHECK(d->saveClass == "/ModUpdaterSpike/SaveGame_ModUpdaterSpike.SaveGame_ModUpdaterSpike_C");
    CHECK(std::get<std::string>(*d->Find("S")) == "héllo 世界 from agent");
    CHECK(std::get<bool>(*d->Find("B")) == true);
    CHECK(std::get<int32_t>(*d->Find("I")) == 1234);
    CHECK(std::get<std::vector<std::string>>(*d->Find("SA")) == std::vector<std::string>{"x", "y", "z"});
    CHECK(std::get<std::vector<int32_t>>(*d->Find("IA")) == std::vector<int32_t>{7, 8, 9});
    // UE 5.5 Blueprint "Float" variables are doubles.
    CHECK(std::get<std::vector<double>>(*d->Find("FA")) == std::vector<double>{0.25, 0.75});
}

TEST_CASE("matches_spike_agent_save") {
    // The game re-saved our file without changing a byte, so our writer matches the engine's layout exactly.
    auto game = ReadFile("spike_game_echo.sav");
    auto d = mu::ParseSave(game);
    REQUIRE(d);
    CHECK(mu::WriteSave(*d) == game);
    CHECK(ReadFile("spike_agent.sav") == game);
}

TEST_CASE("embedded_header_matches_game_save") {
    auto d = mu::ParseSave(ReadFile("spike_game_echo.sav"));
    REQUIRE(d);
    CHECK(mu::GameSaveHeader().raw == d->header.raw);
}
