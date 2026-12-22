/**
 * @file EngineModule.hpp
 * @brief Composable engine subsystem interface attached to `EngineCore`.
 */
#ifndef BGL_ENGINE_ENGINEMODULE_HPP
#define BGL_ENGINE_ENGINEMODULE_HPP

#include "core/Types.hpp"
#include <string_view>

namespace bgl::engine {

class EngineCore;

/**
 * @class IEngineModule
 * @brief Lifecycle hook interface for modular runtime subsystems (physics, AI, telemetry, game modes).
 */
class IEngineModule {
public:
    virtual ~IEngineModule() = default;

    [[nodiscard]] virtual std::string_view Name() const noexcept = 0;

    virtual core::Result<void> OnAttach(EngineCore& core) {
        (void)core;
        return {};
    }

    virtual void OnFixedUpdate(EngineCore& core, float fixedDt) {
        (void)core;
        (void)fixedDt;
    }

    virtual void OnUpdate(EngineCore& core, float dt) {
        (void)core;
        (void)dt;
    }

    virtual void OnDetach(EngineCore& core) { (void)core; }
};

} // namespace bgl::engine

#endif // BGL_ENGINE_ENGINEMODULE_HPP

