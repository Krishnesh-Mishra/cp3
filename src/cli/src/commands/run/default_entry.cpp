#include "detail/core/commands.hpp"
#include "detail/pkg/package_json.hpp"

namespace cp3::cli {

std::string defaultEntryFile() {
    std::error_code ec;
    auto cwd = fs::current_path(ec);
    fs::path root;
    if (findPackageRoot(cwd, root)) {
        JsonValue manifest;
        std::string err;
        if (!loadPackageJson(root, manifest, err)) return {};
        return (root / packageMain(manifest)).string();
    }
    for (const char* rel : {"src/index.cp3", "src/main.cp3", "index.cp3",
                            "main.cp3"}) {
        const fs::path candidate = cwd / rel;
        if (fs::exists(candidate, ec)) return candidate.string();
    }
    return {};
}

}  // namespace cp3::cli
