// =============================================================================
// cp3/module.cpp - CompilationUnit ownership + the module graph.
//
// The graph is intentionally small: ModuleGraph owns every unit and the import
// edges, and compilationOrder() produces a depth-first post-order that mirrors
// ES-module evaluation order (docs/language-spec/18-modules-imports.md).
// =============================================================================
#include "cp3/meta/module.hpp"

#include <cstdint>
#include <string>
#include <utility>

namespace cp3 {

const char* moduleResolutionName(ModuleResolution r) noexcept {
    switch (r) {
        case ModuleResolution::Local:   return "Local";
        case ModuleResolution::Std:     return "Std";
        case ModuleResolution::Package: return "Package";
        case ModuleResolution::Native:  return "Native";
        case ModuleResolution::Cpp:     return "Cpp";
        case ModuleResolution::Unknown: return "Unknown";
    }
    return "Unknown";
}

const char* preludeKindName(PreludeKind k) noexcept {
    switch (k) {
        case PreludeKind::None:   return "None";
        case PreludeKind::Same:   return "Same";
        case PreludeKind::Strong: return "Strong";
        case PreludeKind::Weak:   return "Weak";
    }
    return "None";
}

CompilationUnit* ModuleGraph::addUnit(const SourceFile* file) {
    auto unit = std::make_unique<CompilationUnit>(file);
    unit->id = static_cast<std::uint32_t>(storage_.size());
    if (file != nullptr && unit->moduleName.empty()) {
        unit->moduleName = file->canonicalPath;
    }
    CompilationUnit* raw = unit.get();
    storage_.push_back(std::move(unit));
    unitsView_.push_back(raw);
    return raw;
}

CompilationUnit* ModuleGraph::unit(std::uint32_t id) const {
    if (id >= unitsView_.size()) {
        return nullptr;
    }
    return unitsView_[id];
}

void ModuleGraph::addDependency(ModuleDependency dep) {
    deps_.push_back(std::move(dep));
}

void ModuleGraph::addNativeBinding(NativeBinding binding) {
    // Multiple packages can import the same installed binding.
    for (NativeBinding& existing : nativeBindings_) {
        if (existing.dir == binding.dir) {
            for (auto& root : binding.packageRoots) {
                if (std::find(existing.packageRoots.begin(), existing.packageRoots.end(), root) ==
                    existing.packageRoots.end()) {
                    existing.packageRoots.push_back(std::move(root));
                }
            }
            return;
        }
    }
    nativeBindings_.push_back(std::move(binding));
}

const NativeBinding* ModuleGraph::findNativeBinding(const std::string& id) const {
    for (const NativeBinding& binding : nativeBindings_) {
        if (binding.id == id) return &binding;
    }
    return nullptr;
}

std::vector<CompilationUnit*> ModuleGraph::compilationOrder() const {
    return entry_ ? compilationOrder(*entry_) : std::vector<CompilationUnit*>{};
}

std::vector<CompilationUnit*> ModuleGraph::compilationOrder(CompilationUnit& root) const {
    std::vector<CompilationUnit*> order;

    std::vector<bool> visited(storage_.size(), false);

    // Iterative DFS post-order so deep import chains cannot overflow the stack.
    // Each frame tracks which outgoing edge we are about to explore.
    struct Frame {
        CompilationUnit* node;
        std::size_t nextEdge;
    };
    std::vector<Frame> stack;
    stack.push_back({&root, 0});
    visited[root.id] = true;

    while (!stack.empty()) {
        Frame& frame = stack.back();
        std::size_t edge = frame.nextEdge;

        // Find the next resolved edge out of this node.
        CompilationUnit* next = nullptr;
        while (edge < deps_.size()) {
            const ModuleDependency& dep = deps_[edge];
            ++edge;
            if (dep.importer != frame.node->id) {
                continue;
            }
            if (!dep.resolved || dep.imported == UINT32_MAX) {
                continue;
            }
            CompilationUnit* imported = unit(dep.imported);
            if (imported == nullptr || visited[imported->id]) {
                continue;  // already scheduled - cycle tolerated
            }
            next = imported;
            break;
        }
        frame.nextEdge = edge;

        if (next != nullptr) {
            visited[next->id] = true;
            stack.push_back({next, 0});
            continue;
        }

        // No further unvisited dependencies: emit this unit (post-order).
        order.push_back(frame.node);
        stack.pop_back();
    }

    return order;
}

std::vector<CompilationUnit*> ModuleGraph::programOrder() const {
    auto order = compilationOrder();
    std::vector<bool> emitted(unitsView_.size(), false);
    for (auto* unit : order) emitted[unit->id] = true;
    for (auto* root : unitsView_) {
        if (!root->isWorkerEntry) continue;
        for (auto* unit : compilationOrder(*root)) {
            if (emitted[unit->id]) continue;
            emitted[unit->id] = true;
            order.push_back(unit);
        }
    }
    return order;
}

CompilationUnit* ModuleGraph::importWorkerGraph(ModuleGraph&& graph) {
    if (!graph.entry()) return nullptr;
    const auto workerId = graph.entry()->id;
    std::vector<CompilationUnit*> mapped(graph.units().size());
    std::vector<bool> added(mapped.size(), false);
    for (auto* source : graph.units()) {
        const auto oldId = source->id;
        const auto samePath = [&](const CompilationUnit* candidate) {
            return candidate->file == source->file ||
                   (candidate->file && source->file &&
                    !source->file->canonicalPath.empty() &&
                    candidate->file->canonicalPath == source->file->canonicalPath);
        };
        const auto existing = std::find_if(unitsView_.begin(), unitsView_.end(), samePath);
        if (existing != unitsView_.end()) {
            mapped[oldId] = *existing;
            continue;
        }
        auto* target = addUnit(source->file);
        const auto id = target->id;
        *target = std::move(*source);
        target->id = id;
        target->isEntry = false;
        mapped[oldId] = target;
        added[oldId] = true;
    }
    for (std::size_t oldId = 0; oldId < mapped.size(); ++oldId) {
        if (!added[oldId]) continue;
        for (auto& prelude : mapped[oldId]->injectedPreludes) prelude = mapped[prelude]->id;
    }
    for (auto& edge : graph.deps_) {
        if (!added[edge.importer]) continue;
        edge.importer = mapped[edge.importer]->id;
        if (edge.imported != UINT32_MAX) edge.imported = mapped[edge.imported]->id;
        addDependency(std::move(edge));
    }
    for (auto& binding : graph.nativeBindings_) addNativeBinding(std::move(binding));
    auto* worker = mapped[workerId];
    worker->isWorkerEntry = true;
    return worker;
}

}  // namespace cp3
