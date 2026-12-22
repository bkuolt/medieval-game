/**
 * @file RenderGraph.cpp
 * @brief DAG compilation, dead-pass culling, topological sort, and transient GPU texture aliasing.
 */
#include "gpu/RenderGraph.hpp"
#include "core/MemoryTracker.hpp"
#include <algorithm>
#include <queue>
#include <unordered_set>

namespace bgl::gpu {

RGTextureHandle RGPassBuilder::ReadTexture(RGTextureHandle handle) {
    if (handle.IsValid()) {
        reads_.push_back(handle.id);
    }
    return handle;
}

RGTextureHandle RGPassBuilder::WriteColor(RGTextureHandle handle) {
    if (handle.IsValid()) {
        writes_.push_back(handle.id);
    }
    return handle;
}

RGTextureHandle RGPassBuilder::WriteDepth(RGTextureHandle handle) {
    if (handle.IsValid()) {
        writes_.push_back(handle.id);
    }
    return handle;
}

RGTextureBinding RGResourceMap::Get(RGTextureHandle handle) const noexcept {
    if (!handle.IsValid() || handle.id >= resolved_.size()) {
        return {};
    }
    return resolved_[handle.id];
}

void RenderGraph::Shutdown() noexcept {
    ResetFrame();
    for (auto& slot : texturePool_) {
        slot.view.Reset();
        slot.texture.Reset();
    }
    texturePool_.clear();
}

void RenderGraph::ResetFrame() noexcept {
    resources_.clear();
    passes_.clear();
    compiledOrder_.clear();
    resolvedBindings_.clear();
    for (auto& slot : texturePool_) {
        slot.busyUntilOrderIdx = 0;
        slot.inUse = false;
    }
    compiled_ = false;
}

RGTextureHandle RenderGraph::ImportTexture(std::string_view name, rhi::TextureHandle texture,
                                           rhi::TextureViewHandle view, const RGTextureDesc& desc) {
    const uint32_t id{static_cast<uint32_t>(resources_.size())};
    ResourceRecord rec{};
    rec.name = std::string{name};
    rec.desc = desc;
    rec.imported = true;
    rec.importedTex = texture;
    rec.importedView = view;
    resources_.push_back(std::move(rec));
    return RGTextureHandle{id};
}

RGTextureHandle RenderGraph::CreateTransient(std::string_view name, const RGTextureDesc& desc) {
    const uint32_t id{static_cast<uint32_t>(resources_.size())};
    ResourceRecord rec{};
    rec.name = std::string{name};
    rec.desc = desc;
    rec.desc.debugName = std::string{name};
    rec.imported = false;
    resources_.push_back(std::move(rec));
    return RGTextureHandle{id};
}

void RenderGraph::AddPass(std::string_view name, const SetupFn& setupFn, ExecuteFn executeFn) {
    RGPassBuilder builder{};
    if (setupFn) {
        setupFn(builder);
    }
    passes_.push_back(PassRecord{
        .name = std::string{name},
        .reads = std::move(builder.reads_),
        .writes = std::move(builder.writes_),
        .hasSideEffect = builder.hasSideEffect_,
        .culled = false,
        .execute = std::move(executeFn),
    });
    compiled_ = false;
}

core::Result<void> RenderGraph::Compile() {
    compiledOrder_.clear();
    const uint32_t passCount{static_cast<uint32_t>(passes_.size())};
    if (passCount == 0u) {
        compiled_ = true;
        return {};
    }

    // Track last writer per resource in declaration order to build producer -> consumer edges
    std::vector<uint32_t> lastWriter(resources_.size(), std::numeric_limits<uint32_t>::max());
    std::vector<std::vector<uint32_t>> adj(passCount);
    std::vector<uint32_t> inDegree(passCount, 0u);

    auto addEdge = [&](uint32_t from, uint32_t to) {
        if (from == to || from >= passCount || to >= passCount) {
            return;
        }
        auto& list{adj[from]};
        if (std::find(list.begin(), list.end(), to) == list.end()) {
            list.push_back(to);
            ++inDegree[to];
        }
    };

    for (uint32_t p{0}; p < passCount; ++p) {
        for (uint32_t rId : passes_[p].reads) {
            if (rId < resources_.size() && lastWriter[rId] != std::numeric_limits<uint32_t>::max()) {
                addEdge(lastWriter[rId], p);
            }
        }
        for (uint32_t wId : passes_[p].writes) {
            if (wId < resources_.size()) {
                if (lastWriter[wId] != std::numeric_limits<uint32_t>::max()) {
                    addEdge(lastWriter[wId], p);
                }
                lastWriter[wId] = p;
            }
        }
    }

    // Dead-pass culling: backward reachability from side-effect passes or imported-resource writers
    std::vector<bool> alive(passCount, false);
    std::vector<uint32_t> workStack;
    for (uint32_t p{0}; p < passCount; ++p) {
        bool writesImported{false};
        for (uint32_t wId : passes_[p].writes) {
            if (wId < resources_.size() && resources_[wId].imported) {
                writesImported = true;
                break;
            }
        }
        if (passes_[p].hasSideEffect || writesImported) {
            alive[p] = true;
            workStack.push_back(p);
        }
    }

    // Reverse edges for backward liveness walk
    std::vector<std::vector<uint32_t>> revAdj(passCount);
    for (uint32_t u{0}; u < passCount; ++u) {
        for (uint32_t v : adj[u]) {
            revAdj[v].push_back(u);
        }
    }
    while (!workStack.empty()) {
        const uint32_t cur{workStack.back()};
        workStack.pop_back();
        for (uint32_t dep : revAdj[cur]) {
            if (!alive[dep]) {
                alive[dep] = true;
                workStack.push_back(dep);
            }
        }
    }

    for (uint32_t p{0}; p < passCount; ++p) {
        passes_[p].culled = !alive[p];
    }

    // Kahn's topological sort over all passes, keeping only alive passes in compiledOrder_
    std::priority_queue<uint32_t, std::vector<uint32_t>, std::greater<uint32_t>> ready;
    for (uint32_t p{0}; p < passCount; ++p) {
        if (inDegree[p] == 0u) {
            ready.push(p);
        }
    }
    size_t visitedCount{0};
    while (!ready.empty()) {
        const uint32_t u{ready.top()};
        ready.pop();
        ++visitedCount;
        if (alive[u]) {
            compiledOrder_.push_back(u);
        }
        for (uint32_t v : adj[u]) {
            if (--inDegree[v] == 0u) {
                ready.push(v);
            }
        }
    }
    if (visitedCount != passCount) {
        return std::unexpected("RenderGraph::Compile detected a dependency cycle");
    }

    // Compute transient resource lifetimes in compiled order and alias pooled slots
    for (auto& res : resources_) {
        res.firstUsePass = std::numeric_limits<uint32_t>::max();
        res.lastUsePass = 0u;
        res.poolSlot = std::numeric_limits<size_t>::max();
    }
    for (uint32_t orderIdx{0}; orderIdx < static_cast<uint32_t>(compiledOrder_.size()); ++orderIdx) {
        const auto& pass{passes_[compiledOrder_[orderIdx]]};
        auto touch = [&](uint32_t rId) {
            if (rId >= resources_.size() || resources_[rId].imported) {
                return;
            }
            resources_[rId].firstUsePass = std::min(resources_[rId].firstUsePass, orderIdx);
            resources_[rId].lastUsePass = std::max(resources_[rId].lastUsePass, orderIdx);
        };
        for (uint32_t rId : pass.reads) touch(rId);
        for (uint32_t wId : pass.writes) touch(wId);
    }

    // Assign transient slots greedily across non-overlapping lifetimes
    for (auto& slot : texturePool_) {
        slot.busyUntilOrderIdx = 0;
        slot.inUse = false;
    }
    std::vector<uint32_t> transientIds;
    for (uint32_t i{0}; i < static_cast<uint32_t>(resources_.size()); ++i) {
        if (!resources_[i].imported && resources_[i].firstUsePass <= resources_[i].lastUsePass) {
            transientIds.push_back(i);
        }
    }
    std::sort(transientIds.begin(), transientIds.end(), [&](uint32_t a, uint32_t b) {
        return resources_[a].firstUsePass < resources_[b].firstUsePass;
    });

    for (uint32_t rId : transientIds) {
        auto& rec{resources_[rId]};
        size_t chosenSlot{std::numeric_limits<size_t>::max()};
        for (size_t s{0}; s < texturePool_.size(); ++s) {
            auto& slot{texturePool_[s]};
            if (slot.desc.CompatibleForAliasing(rec.desc) && (!slot.inUse || slot.busyUntilOrderIdx < rec.firstUsePass)) {
                chosenSlot = s;
                break;
            }
        }
        if (chosenSlot == std::numeric_limits<size_t>::max()) {
            chosenSlot = texturePool_.size();
            texturePool_.push_back(PooledTextureSlot{.desc = rec.desc});
        }
        texturePool_[chosenSlot].inUse = true;
        texturePool_[chosenSlot].busyUntilOrderIdx = rec.lastUsePass;
        rec.poolSlot = chosenSlot;
    }

    compiled_ = true;
    return {};
}

core::Result<void> RenderGraph::Execute(rhi::CommandEncoder& encoder) {
    if (!compiled_) {
        if (auto res{Compile()}; !res) {
            return res;
        }
    }

    resolvedBindings_.assign(resources_.size(), RGTextureBinding{});
    for (size_t i{0}; i < resources_.size(); ++i) {
        const auto& rec{resources_[i]};
        if (rec.imported) {
            resolvedBindings_[i] = RGTextureBinding{.texture = rec.importedTex, .view = rec.importedView};
            continue;
        }
        if (rec.poolSlot < texturePool_.size() && device_ && device_->IsValid()) {
            auto& slot{texturePool_[rec.poolSlot]};
            if (!slot.texture) {
                auto texRes{device_->CreateTexture({
                    .label = rec.desc.debugName,
                    .size = {rec.desc.width, rec.desc.height, 1u},
                    .mipLevelCount = 1u,
                    .sampleCount = rec.desc.sampleCount,
                    .dimension = rhi::TextureDimension::Tex2D,
                    .format = rec.desc.format,
                    .usage = rec.desc.usage,
                })};
                if (!texRes) {
                    return std::unexpected(texRes.error());
                }
                const std::string viewLabel{rec.desc.debugName + "_View"};
                auto viewRes{device_->CreateTextureView(texRes->Get(), {
                                                                           .label = viewLabel,
                                                                           .format = rec.desc.format,
                                                                           .dimension = rhi::TextureViewDimension::View2D,
                                                                       })};
                if (!viewRes) {
                    return std::unexpected(viewRes.error());
                }
                slot.texture = std::move(*texRes);
                slot.view = std::move(*viewRes);
            }
            resolvedBindings_[i] = RGTextureBinding{.texture = slot.texture.Get(), .view = slot.view.Get()};
        }
    }

    const RGResourceMap resMap{resolvedBindings_};
    for (uint32_t passIdx : compiledOrder_) {
        const auto& pass{passes_[passIdx]};
        if (!pass.culled && pass.execute) {
            pass.execute(encoder, resMap);
        }
    }
    return {};
}

size_t RenderGraph::GetAssignedPoolSlot(RGTextureHandle handle) const noexcept {
    if (!handle.IsValid() || handle.id >= resources_.size()) {
        return std::numeric_limits<size_t>::max();
    }
    return resources_[handle.id].poolSlot;
}

} // namespace bgl::gpu
