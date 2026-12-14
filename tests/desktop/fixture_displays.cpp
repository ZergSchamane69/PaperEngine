// Linked only into the CTest executable. Production links the real display provider.
#include "runtime/platform.hpp"
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>

namespace paper {
std::vector<Monitor> displays() {
    wchar_t* raw{};
    size_t length{};
    if (_wdupenv_s(&raw,&length,L"PAPER_TEST_DISPLAYS") || !raw)
        throw std::runtime_error("missing fixture path");
    std::unique_ptr<wchar_t,decltype(&std::free)> path(raw,std::free);
    std::ifstream file{std::filesystem::path(raw)};
    std::vector<Monitor> monitors;
    std::string line;
    while (std::getline(file,line)) {
        std::istringstream row(line);
        Monitor m;
        std::string source;
        UINT hz{}, rotation{};
        if (!(row >> source >> m.rect.left >> m.rect.top >> m.rect.right >> m.rect.bottom >> m.dpi >> hz >> rotation))
            throw std::runtime_error("incomplete fixture snapshot");
        m.source.assign(source.begin(),source.end());
        m.work = m.rect;
        m.targets.push_back({m.source,m.source,hz,1,rotation});
        monitors.push_back(std::move(m));
    }
    if (monitors.empty()) throw std::runtime_error("no active fixture target");
    return monitors;
}
}
