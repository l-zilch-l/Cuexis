#pragma once

//  World - owner-thread wrapper around the EnTT registry
//  Accessed through the withRegistry() callback; returning internal registry pointers or
//  references is forbidden
//  ThreadChecker enforces owner-thread access (Debug assert); concurrent access is not supported
//  World does not depend on the SDL, OpenGL, Chart or Asset modules

#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include <entt/entity/registry.hpp>

#include <cuexis/core/result.hpp>
#include <cuexis/core/thread_checker.hpp>
#include <cuexis/world/components.hpp>

namespace cuexis::runtime {
class RuntimeSession;
}

namespace cuexis::world {
namespace detail {
class TransformUpdate;
struct WorldTestAccess;
struct WorldMemoryAccess;
} // namespace detail

class World final {
  private:
    class CallbackScope final {
      public:
        explicit CallbackScope(bool& active) noexcept : active_(active) {
            active_ = true;
        }
        ~CallbackScope() noexcept {
            active_ = false;
        }

        CallbackScope(const CallbackScope&) = delete;
        CallbackScope& operator=(const CallbackScope&) = delete;

      private:
        bool& active_;
    };

  public:
    World();
    ~World();

    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;

    // The callback runs synchronously on the owner thread and is never retained. It must not
    // re-enter this World or retain Registry references beyond the call.
    template <typename Callback>
    [[nodiscard]] auto withRegistry(Callback&& callback)
        -> core::GuardedInvokeResult<Callback&&, entt::registry&> {
        threadChecker_.assertCurrent();

        using ReturnType = std::invoke_result_t<Callback&&, entt::registry&>;
        static_assert(!std::is_reference_v<ReturnType>,
                      "World registry callbacks must not return references");
        static_assert(!std::is_pointer_v<std::remove_cv_t<ReturnType>>,
                      "World registry callbacks must not return pointers");

        if (callbackActive_) {
            return core::unexpected(core::Error{"world.callback.reentrant",
                                                "World registry callback must not be reentrant"});
        }
        CallbackScope callbackScope{callbackActive_};
        return core::invokeGuarded("world.callback.exception",
                                   "World registry callback raised an exception",
                                   std::forward<Callback>(callback), registry_);
    }

    template <typename Callback>
    [[nodiscard]] auto withRegistry(Callback&& callback) const
        -> core::GuardedInvokeResult<Callback&&, const entt::registry&> {
        threadChecker_.assertCurrent();

        using ReturnType = std::invoke_result_t<Callback&&, const entt::registry&>;
        static_assert(!std::is_reference_v<ReturnType>,
                      "World registry callbacks must not return references");
        static_assert(!std::is_pointer_v<std::remove_cv_t<ReturnType>>,
                      "World registry callbacks must not return pointers");

        if (callbackActive_) {
            return core::unexpected(core::Error{"world.callback.reentrant",
                                                "World registry callback must not be reentrant"});
        }
        CallbackScope callbackScope{callbackActive_};
        return core::invokeGuarded("world.callback.exception",
                                   "World registry callback raised an exception",
                                   std::forward<Callback>(callback), registry_);
    }

  private:
    struct TransformCacheEntry final {
        entt::entity entity{entt::null};
        entt::entity parent{entt::null};
        std::optional<std::size_t> parentIndex;
        TransformComponent local{};
        core::Mat4 localMatrix{};
        core::Mat4 world{};
        std::vector<std::size_t> children;
        std::size_t orderIndex{};
    };

    friend auto updateWorldTransforms(World& world) -> core::Result<void>;
    friend class detail::TransformUpdate;
    friend struct detail::WorldTestAccess;
    friend struct detail::WorldMemoryAccess;
    friend class cuexis::runtime::RuntimeSession;

    entt::registry registry_{};
    std::vector<TransformCacheEntry> transformCache_;
    std::vector<std::size_t> transformOrder_;
    //  Caller-maintained trust flag: RuntimeSession invalidates it on the mutable withWorld()
    //  boundary (runtime_session.hpp); updateWorldTransforms() still validates cache topology
    //  before using it. World does not invalidate this flag on its own.
    bool transformCacheValid_{false};
    mutable bool callbackActive_{false};
    core::ThreadChecker threadChecker_{};
    std::unique_ptr<detail::TransformUpdate> transformUpdateScratch_;
};

} // namespace cuexis::world
