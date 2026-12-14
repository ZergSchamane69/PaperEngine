#pragma once
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>

namespace paper {
namespace json = winrt::Windows::Data::Json;
inline json::JsonObject readJson(const std::filesystem::path& path, size_t budget) {
    std::ifstream input(path,std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open JSON file");
    const auto end = input.tellg();
    if (end < 0 || uint64_t(end)>budget) throw std::runtime_error("JSON file exceeds input budget");
    std::string bytes(static_cast<size_t>(end),'\0');
    input.seekg(0);
    if (!input.read(bytes.data(),end) || input.peek()!=std::char_traits<char>::eof() || input.bad())
        throw std::runtime_error("JSON file changed or could not be read");
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0,3);
    return json::JsonObject::Parse(winrt::to_hstring(bytes));
}
inline int64_t exactInt(double value, int64_t minimum, int64_t maximum) {
    if (!std::isfinite(value) || std::trunc(value)!=value ||
        value<static_cast<double>(minimum) || value>static_cast<double>(maximum))
        throw std::invalid_argument("expected integer in supported range");
    return static_cast<int64_t>(value);
}
}
