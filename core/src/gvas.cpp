#include <mu/gvas.h>

#include <windows.h>

#include <cstring>

namespace mu {
namespace {
// UE 5.4+ property tag flags (EPropertyTagFlags).
constexpr uint8_t kHasArrayIndex = 0x01;
constexpr uint8_t kHasPropertyGuid = 0x02;
constexpr uint8_t kBoolTrue = 0x10;

struct TypeName {
    std::string name;
    std::vector<TypeName> params;
};

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string WideToUtf8(const wchar_t* w, size_t len) {
    if (len == 0) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, static_cast<int>(len), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, static_cast<int>(len), s.data(), n, nullptr, nullptr);
    return s;
}

class Reader {
public:
    explicit Reader(std::span<const uint8_t> b) : b_(b) {}
    bool ok() const { return ok_; }
    size_t pos() const { return pos_; }
    size_t remaining() const { return b_.size() - pos_; }

    bool Bytes(void* out, size_t n) {
        if (!ok_ || remaining() < n) { ok_ = false; return false; }
        std::memcpy(out, b_.data() + pos_, n);
        pos_ += n;
        return true;
    }
    void Skip(size_t n) {
        if (!ok_ || remaining() < n) { ok_ = false; return; }
        pos_ += n;
    }
    template <class T> T Get() {
        T v{};
        Bytes(&v, sizeof(T));
        return v;
    }
    std::string FString() {
        int32_t n = Get<int32_t>();
        if (!ok_ || n == 0) return {};
        if (n > 0) {
            if (static_cast<size_t>(n) > remaining()) { ok_ = false; return {}; }
            // 8-bit strings are Latin-1; convert to UTF-8.
            std::wstring w;
            for (int32_t i = 0; i < n - 1; ++i) w.push_back(static_cast<wchar_t>(b_[pos_ + static_cast<size_t>(i)]));
            pos_ += static_cast<size_t>(n);
            return WideToUtf8(w.data(), w.size());
        }
        if (n == INT32_MIN) { ok_ = false; return {}; }
        size_t units = static_cast<size_t>(-n);
        if (units * 2 > remaining()) { ok_ = false; return {}; }
        std::wstring w(units, L'\0');
        Bytes(w.data(), units * 2);
        return WideToUtf8(w.data(), units - 1);
    }
    TypeName Type(int depth = 0) {
        TypeName t;
        if (depth > 16) { ok_ = false; return t; }
        t.name = FString();
        int32_t count = Get<int32_t>();
        if (count < 0 || count > 64) { ok_ = false; return t; }
        for (int32_t i = 0; i < count && ok_; ++i) t.params.push_back(Type(depth + 1));
        return t;
    }

private:
    std::span<const uint8_t> b_;
    size_t pos_ = 0;
    bool ok_ = true;
};

class Writer {
public:
    std::vector<uint8_t> out;
    void Bytes(const void* p, size_t n) {
        auto c = static_cast<const uint8_t*>(p);
        out.insert(out.end(), c, c + n);
    }
    template <class T> void Put(T v) { Bytes(&v, sizeof(T)); }
    void FString(const std::string& s) {
        if (s.empty()) { Put<int32_t>(0); return; }
        bool ascii = true;
        for (unsigned char c : s) ascii &= c < 0x80;
        if (ascii) {
            Put<int32_t>(static_cast<int32_t>(s.size() + 1));
            Bytes(s.data(), s.size());
            Put<uint8_t>(0);
            return;
        }
        std::wstring w = Utf8ToWide(s);
        Put<int32_t>(-static_cast<int32_t>(w.size() + 1));
        Bytes(w.data(), w.size() * 2);
        Put<uint16_t>(0);
    }
    void Type(const char* name, const char* param = nullptr) {
        FString(name);
        Put<int32_t>(param ? 1 : 0);
        if (param) { FString(param); Put<int32_t>(0); }
    }
};

bool IsLeaf(const TypeName& t, const char* name) { return t.name == name && t.params.empty(); }

// Reads a modelled value from `value`; nullopt if the type isn't one we model.
std::optional<PropValue> ReadValue(const TypeName& type, uint8_t flags, std::span<const uint8_t> value) {
    Reader r(value);
    if (IsLeaf(type, "BoolProperty")) {
        if (!value.empty() || (flags & ~kBoolTrue) != 0) return std::nullopt;
        return PropValue{(flags & kBoolTrue) != 0};
    }
    if (flags != 0) return std::nullopt;
    std::optional<PropValue> v;
    if (IsLeaf(type, "IntProperty")) v = r.Get<int32_t>();
    else if (IsLeaf(type, "FloatProperty")) v = r.Get<float>();
    else if (IsLeaf(type, "DoubleProperty")) v = r.Get<double>();
    else if (IsLeaf(type, "StrProperty")) v = r.FString();
    else if (type.name == "ArrayProperty" && type.params.size() == 1) {
        const auto& inner = type.params[0];
        int32_t n = r.Get<int32_t>();
        if (n < 0 || static_cast<size_t>(n) > value.size()) return std::nullopt;
        if (IsLeaf(inner, "StrProperty")) {
            std::vector<std::string> a;
            for (int32_t i = 0; i < n && r.ok(); ++i) a.push_back(r.FString());
            v = std::move(a);
        } else if (IsLeaf(inner, "IntProperty")) {
            std::vector<int32_t> a;
            for (int32_t i = 0; i < n && r.ok(); ++i) a.push_back(r.Get<int32_t>());
            v = std::move(a);
        } else if (IsLeaf(inner, "FloatProperty")) {
            std::vector<float> a;
            for (int32_t i = 0; i < n && r.ok(); ++i) a.push_back(r.Get<float>());
            v = std::move(a);
        } else if (IsLeaf(inner, "DoubleProperty")) {
            std::vector<double> a;
            for (int32_t i = 0; i < n && r.ok(); ++i) a.push_back(r.Get<double>());
            v = std::move(a);
        }
    }
    if (!v || !r.ok() || r.remaining() != 0) return std::nullopt;
    return v;
}

void WriteProp(Writer& w, const std::string& name, const PropValue& value) {
    if (auto raw = std::get_if<RawProp>(&value)) {
        w.Bytes(raw->bytes.data(), raw->bytes.size());
        return;
    }
    Writer body;
    uint8_t flags = 0;
    w.FString(name);
    std::visit(
        [&](const auto& v) {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, bool>) { w.Type("BoolProperty"); flags = v ? kBoolTrue : 0; }
            else if constexpr (std::is_same_v<T, int32_t>) { w.Type("IntProperty"); body.Put(v); }
            else if constexpr (std::is_same_v<T, float>) { w.Type("FloatProperty"); body.Put(v); }
            else if constexpr (std::is_same_v<T, double>) { w.Type("DoubleProperty"); body.Put(v); }
            else if constexpr (std::is_same_v<T, std::string>) { w.Type("StrProperty"); body.FString(v); }
            else if constexpr (std::is_same_v<T, std::vector<std::string>>) {
                w.Type("ArrayProperty", "StrProperty");
                body.Put(static_cast<int32_t>(v.size()));
                for (const auto& s : v) body.FString(s);
            } else if constexpr (std::is_same_v<T, std::vector<int32_t>>) {
                w.Type("ArrayProperty", "IntProperty");
                body.Put(static_cast<int32_t>(v.size()));
                for (auto x : v) body.Put(x);
            } else if constexpr (std::is_same_v<T, std::vector<float>>) {
                w.Type("ArrayProperty", "FloatProperty");
                body.Put(static_cast<int32_t>(v.size()));
                for (auto x : v) body.Put(x);
            } else if constexpr (std::is_same_v<T, std::vector<double>>) {
                w.Type("ArrayProperty", "DoubleProperty");
                body.Put(static_cast<int32_t>(v.size()));
                for (auto x : v) body.Put(x);
            }
        },
        value);
    w.Put(static_cast<int32_t>(body.out.size()));
    w.Put(flags);
    w.Bytes(body.out.data(), body.out.size());
}
}  // namespace

std::vector<uint8_t> XorBytes(std::span<const uint8_t> bytes) {
    std::vector<uint8_t> out(bytes.begin(), bytes.end());
    for (auto& b : out) b ^= 0xFF;
    return out;
}

const PropValue* GvasDoc::Find(std::string_view name) const {
    for (const auto& [n, v] : props)
        if (n == name) return &v;
    return nullptr;
}

std::optional<GvasDoc> ParseSave(std::span<const uint8_t> fileBytes) {
    const std::vector<uint8_t> b = XorBytes(fileBytes);
    Reader r(b);
    char magic[4] = {};
    r.Bytes(magic, 4);
    if (!r.ok() || std::memcmp(magic, "GVAS", 4) != 0) return std::nullopt;
    const int32_t saveVersion = r.Get<int32_t>();
    r.Get<int32_t>();  // UE4 package version
    if (saveVersion >= 3) r.Get<int32_t>();  // UE5 package version
    r.Skip(2 + 2 + 2 + 4);  // engine major/minor/patch, changelist
    r.FString();             // branch
    r.Get<int32_t>();        // custom version format
    const int32_t customCount = r.Get<int32_t>();
    if (customCount < 0 || customCount > 4096) return std::nullopt;
    r.Skip(static_cast<size_t>(customCount) * 20);
    if (!r.ok()) return std::nullopt;

    GvasDoc doc;
    doc.header.raw.assign(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(r.pos()));
    doc.saveClass = r.FString();
    if (r.Get<uint8_t>() != 0) return std::nullopt;  // serialization control extensions: none expected

    while (r.ok()) {
        const size_t tagStart = r.pos();
        std::string name = r.FString();
        if (!r.ok()) return std::nullopt;
        if (name == "None") break;
        TypeName type = r.Type();
        const int32_t size = r.Get<int32_t>();
        const uint8_t flags = r.Get<uint8_t>();
        if (flags & kHasArrayIndex) r.Get<int32_t>();
        if (flags & kHasPropertyGuid) r.Skip(16);
        if (flags & ~(kHasArrayIndex | kHasPropertyGuid | 0x08 | kBoolTrue)) return std::nullopt;
        if (!r.ok() || size < 0 || static_cast<size_t>(size) > r.remaining()) return std::nullopt;
        std::span<const uint8_t> value(b.data() + r.pos(), static_cast<size_t>(size));
        r.Skip(static_cast<size_t>(size));
        if (auto v = ReadValue(type, flags, value)) {
            doc.props.emplace_back(std::move(name), std::move(*v));
        } else {
            RawProp raw;
            raw.bytes.assign(b.begin() + static_cast<std::ptrdiff_t>(tagStart), b.begin() + static_cast<std::ptrdiff_t>(r.pos()));
            doc.props.emplace_back(std::move(name), std::move(raw));
        }
    }
    if (!r.ok() || r.remaining() != 4 || r.Get<int32_t>() != 0) return std::nullopt;
    return doc;
}

std::vector<uint8_t> WriteSave(const GvasDoc& doc) {
    Writer w;
    w.Bytes(doc.header.raw.data(), doc.header.raw.size());
    w.FString(doc.saveClass);
    w.Put<uint8_t>(0);
    for (const auto& [name, value] : doc.props) WriteProp(w, name, value);
    w.FString("None");
    w.Put<int32_t>(0);
    return XorBytes(w.out);
}
}  // namespace mu
