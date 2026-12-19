# ADR 0001: Generational 64-Bit RHI Handles & RAII Ownership

> **Navigation:** [← Architecture](../ARCHITECTURE.md) · [ADR 0002](0002-color-space-and-depth-conventions.md) · [ADR 0003](0003-wasm-emdawnwebgpu-unification.md)

- **Status:** Accepted
- **Context:** Raw backend pointers (`WGPUBuffer`, `VkImage`) cause use-after-free bugs when resources are destroyed out of order or referenced across async callbacks.
- **Decision:** `bgl::rhi::Handle<Tag>` packs `{uint32_t index, uint32_t generation}` into a 64-bit trivially-copyable non-owning value handle. Ownership is expressed exclusively via `bgl::rhi::Unique<H>` (`bgl::gpu::Owned*`).
- **Consequences:** Stale handle lookups are rejected in `O(1)` via generation mismatch; async callbacks (`MapReadAsync`) must retain an explicit backend reference (`wgpuBufferAddRef`) until unmapped.
