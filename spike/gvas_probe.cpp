// Spike tool: dump a save file, or copy one with some string/int/string-array values replaced.
//   gvas_probe dump <file.sav>
//   gvas_probe write <in.sav> <out.sav> [Name=value | Name=int:42 | Name=list:a,b,c]...
#include <mu/gvas.h>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <windows.h>

namespace {
std::vector<uint8_t> ReadFile(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void Dump(const mu::GvasDoc& d) {
    std::cout << "class: " << d.saveClass << "\n";
    for (const auto& [name, v] : d.props) {
        std::cout << "  " << name << " = ";
        std::visit([](const auto& x) {
            using T = std::decay_t<decltype(x)>;
            if constexpr (std::is_same_v<T, bool>) std::cout << "(bool) " << (x ? "true" : "false");
            else if constexpr (std::is_same_v<T, int32_t>) std::cout << "(int) " << x;
            else if constexpr (std::is_same_v<T, float>) std::cout << "(float) " << x;
            else if constexpr (std::is_same_v<T, double>) std::cout << "(double) " << x;
            else if constexpr (std::is_same_v<T, std::string>) std::cout << "(str) \"" << x << "\"";
            else if constexpr (std::is_same_v<T, mu::RawProp>) std::cout << "(raw, " << x.bytes.size() << " bytes)";
            else {
                std::cout << "(array) [";
                for (size_t i = 0; i < x.size(); ++i) std::cout << (i ? ", " : "") << x[i];
                std::cout << "]";
            }
        }, v);
        std::cout << "\n";
    }
}

std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ',')) out.push_back(item);
    return out;
}
}  // namespace

int wmain(int argc, wchar_t** wargv) {
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), n, nullptr, nullptr);
        s.resize(static_cast<size_t>(n) - 1);
        args.push_back(s);
    }
    if (args.size() >= 6 && args[1] == "request") {
        // request <out.sav> <id> <action 1|2|3> <folder>... : what the menu mod's buttons write.
        mu::GvasDoc d;
        d.header = mu::GameSaveHeader();
        d.saveClass = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C";
        d.props = {{"RequestId", int32_t{std::stoi(args[3])}}, {"Action", int32_t{std::stoi(args[4])}},
                   {"ModFolders", std::vector<std::string>(args.begin() + 5, args.end())}};
        auto out = mu::WriteSave(d);
        std::ofstream(args[2], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
        Dump(d);
        return 0;
    }
    if (args.size() < 3) { std::cerr << "usage: gvas_probe dump <f> | write <in> <out> [k=v]...\n"; return 2; }
    auto doc = mu::ParseSave(ReadFile(args[2].c_str()));
    if (!doc) { std::cerr << "could not parse " << args[2] << "\n"; return 1; }
    if (args[1] == "dump") { Dump(*doc); return 0; }
    if (args[1] == "spike-agent" && args.size() >= 4) {
        // Uses <in> only for its header (engine/custom versions), writes the spike's agent save to <out>.
        doc->saveClass = "/ModUpdaterSpike/SaveGame_ModUpdaterSpike.SaveGame_ModUpdaterSpike_C";
        doc->props = {{"S", std::string("h\xc3\xa9llo \xe4\xb8\x96\xe7\x95\x8c from agent")}, {"B", true}, {"I", int32_t{1234}},
                      {"SA", std::vector<std::string>{"x", "y", "z"}}, {"IA", std::vector<int32_t>{7, 8, 9}},
                      {"FA", std::vector<double>{0.25, 0.75}}};
        auto out = mu::WriteSave(*doc);
        std::ofstream(args[3], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
        Dump(*mu::ParseSave(out));
        return 0;
    }
    if (args[1] != "write" || args.size() < 4) return 2;
    for (size_t i = 4; i < args.size(); ++i) {
        auto eq = args[i].find('=');
        std::string key = args[i].substr(0, eq), val = args[i].substr(eq + 1);
        mu::PropValue v;
        if (val.rfind("int:", 0) == 0) v = int32_t{std::stoi(val.substr(4))};
        else if (val.rfind("list:", 0) == 0) v = Split(val.substr(5));
        else v = val;
        bool found = false;
        for (auto& [n, existing] : doc->props) if (n == key) { existing = v; found = true; }
        if (!found) { std::cerr << "no property " << key << "\n"; return 1; }
    }
    auto bytes = mu::WriteSave(*doc);
    std::ofstream(args[3], std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    Dump(*mu::ParseSave(bytes));
    return 0;
}
