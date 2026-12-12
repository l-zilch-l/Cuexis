// Owning selected-profile execution with the historical rejection-only overloads.

#include "advance_testing.hpp"
#include "execution_kernel.hpp"
#include "execution_testing.hpp"
#include "publication_lifetime.hpp"
#include <cuexis/judgement/canonical_ingress.hpp>
#include <cuexis/judgement/judgement_session.hpp>
#include <cuexis/judgement/runtime_recovery.hpp>
#include <cuexis_internal/presentation_metrics.hpp>

#include <cuexis/core/thread_checker.hpp>
#include <cuexis/judgement/diagnostic.hpp>

#include <algorithm>
#include <cassert>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::judgement {
namespace {

// Internal session reasons; no public diagnostic registration is added.
constexpr std::string_view kLifecycleOrderCode{"judgement.session.operation_state_invalid"};
constexpr std::string_view kLegacyEntryUnsupportedCode{
    "judgement.session.legacy_entry_unsupported"};
//  Spec 9.2 的类别集合是冻结的九类，不新增第十类，所以"会话不在该动词要求的生命周期阶段"这条
//  拒绝必须落在既有九类里：它是一次次序关系错误，按 Spec 3.7.3 第 4、5 条与 7.2 的映射走既有
//  `invalid_relation` 原子失败路径。此前这里输出过 `lifecycle`，那个类别名不在九类里，已删除。
constexpr std::string_view kInvalidRelationCategory{"invalid_relation"};
// Legacy entry rejection keeps the existing capability_disabled category.
constexpr std::string_view kCapabilityDisabledCategory{"capability_disabled"};
constexpr std::string_view kErrorSeverity{"error"};
constexpr std::string_view kLifecycleOrderSummary{
    "the judgement session is not in the lifecycle phase this verb requires"};
constexpr std::string_view kLegacySummary{"the legacy judgement entry is unsupported"};

//  上下文字段路径 token：它们是上下文而不是稳定码，不参与码的等价比较。
constexpr std::string_view kSessionSection{"session"};
constexpr std::string_view kConfigurePath{"configure"};
constexpr std::string_view kPreparePath{"prepare"};
constexpr std::string_view kSubmitPath{"submit"};
constexpr std::string_view kAdvancePath{"advance"};
constexpr std::string_view kQueryPath{"query"};
constexpr std::string_view kSnapshotPath{"snapshot"};
constexpr std::string_view kSeekPath{"seek"};

//  空 token = 该上下文分量对本条诊断不适用（头文件里的 absence 约定），不是任何未冻结角色的默认值。
constexpr std::string_view kAbsent{};

[[nodiscard]] auto rejection(std::string_view code, std::string_view category,
                             std::string_view summary, std::string_view path) -> core::Error {
    const Diagnostic diagnostic{
        .code = code,
        .category = category,
        .severity = kErrorSeverity,
        //  本批次的拒绝都不改变会话状态，因此不会把会话置为 faulted。
        .faulted = false,
        .summary = summary,
        .context =
            DiagnosticContext{
                .fieldPath = DiagnosticFieldPath{.section = kSessionSection, .path = path},
                .requirement = DiagnosticRequirementRef{.kind = kAbsent, .identity = kAbsent},
                .identity = DiagnosticIdentityComponent{.component = kAbsent, .token = kAbsent},
                .budget = nullptr,
                .capabilityId = kAbsent,
                .remediation = kAbsent,
                .rawTime = {},
            },
    };
    return toError(diagnostic);
}

//  生命周期顺序拒绝：动词要求的阶段尚未进入。
[[nodiscard]] auto lifecycleOrderError(std::string_view path) -> core::Error {
    return rejection(kLifecycleOrderCode, kInvalidRelationCategory, kLifecycleOrderSummary, path);
}

// Legacy rejection-only overload; typed execution has its own supported entry.
[[nodiscard]] auto legacyEntryError(std::string_view path) -> core::Error {
    return rejection(kLegacyEntryUnsupportedCode, kCapabilityDisabledCategory, kLegacySummary,
                     path);
}

[[nodiscard]] auto runtimeModeError(std::string_view path) -> core::Error {
    return rejection(kLifecycleOrderCode, kInvalidRelationCategory,
                     "the judgement session is not bound to the requested execution mode", path);
}

[[nodiscard]] auto codecVersionUnsupported(std::string_view path) -> core::Error {
    return rejection("codec.version_unsupported", kInvalidRelationCategory,
                     "the v3 in-memory history has no legacy binary codec", path);
}

[[nodiscard]] auto runtimeInputAction(InputAction action) -> runtime::InputAction {
    switch (action) {
    case InputAction::press:
        return runtime::InputAction::press;
    case InputAction::release:
        return runtime::InputAction::release;
    case InputAction::update:
        return runtime::InputAction::update;
    }
    return runtime::InputAction::update;
}

[[nodiscard]] auto recoveryError(std::string reason, std::string summary) -> core::Error {
    return core::Error{"judgement.execution.relation_invalid", std::move(summary)}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", "/snapshot");
}

[[nodiscard]] auto ownerAccessError() -> core::Error {
    return rejection("session.mutation_rejected", kInvalidRelationCategory,
                     "the judgement session is bound to another thread", "/session/owner")
        .withContext("reason", "wrong_thread");
}

[[nodiscard]] auto validateRuntimeRecovery(const detail::SnapshotStorage& storage,
                                           const RuntimeRecoveryInputs& inputs)
    -> core::Result<void> {
    if (!storage.isRuntimeV3() || !storage.advance) {
        return core::unexpected(
            recoveryError("mode_mismatch", "the snapshot is not a runtime v3 snapshot"));
    }
    if (!inputs.run) {
        return core::unexpected(
            recoveryError("run_missing", "v3 recovery requires the bound run key"));
    }
    const auto& kernel = *storage.advance;
    if (*inputs.run != kernel.run()) {
        return core::unexpected(
            recoveryError("run_mismatch", "the recovery run key does not match the snapshot"));
    }
    if (inputs.prepared.identity() != kernel.preparedIdentity()) {
        return core::unexpected(
            recoveryError("identity_mismatch", "the recovery prepared identity differs"));
    }
    const auto& sourceConfiguration = kernel.sessionConfiguration();
    if (!sourceConfiguration) {
        return core::unexpected(recoveryError("configuration_missing",
                                              "the snapshot has no runtime session configuration"));
    }
    if (!(inputs.configuration == *sourceConfiguration)) {
        return core::unexpected(recoveryError(
            "configuration_mismatch", "the recovery configuration differs from the snapshot"));
    }
    if (inputs.frontier && inputs.frontier != kernel.frontier()) {
        return core::unexpected(
            recoveryError("frontier_mismatch", "the recovery frontier differs from the snapshot"));
    }
    return {};
}

[[nodiscard]] auto runtimeReceipts(std::span<const CanonicalInput> inputs,
                                   std::span<const runtime::IngressReceipt> receipts)
    -> std::vector<InputReceiptPending> {
    std::vector<InputReceiptPending> result;
    result.reserve(receipts.size());
    for (std::size_t index = 0; index < receipts.size(); ++index) {
        const auto& receipt = receipts[index];
        result.push_back(InputReceiptPending{
            inputs[index].key,
            receipt.dispatchTick,
            receipt.forwarded,
            std::nullopt,
            std::nullopt,
        });
    }
    return result;
}

auto validateSeekIdentity(const PreparedIdentity& current, const ReplayArchive& archive)
    -> core::Result<void> {
    if (current != archive.data().identity)
        return core::unexpected(rejection("replay.identity_mismatch", "identity_closure_incomplete",
                                          "Seek identity mismatch", kSeekPath));
    return {};
}

} // namespace

//  会话的全部可变状态。每个成员都标注 owner thread、读取时点、快照归属和重置行为。
struct JudgementSession::Impl final {
    enum class ExecutionMode : std::uint8_t { none, legacy, runtime };

    Impl() : owner(), mode(ExecutionMode::none), configured(false), prepared(false) {}

    //  owner        owner thread：调用 create() 的线程；单线程唯一 owner。
    //               读取时点：每个生命周期动词入口（assertUsable）。
    //               快照归属：不属于任何投影或快照，二者自持有。
    //               重置行为：reset 不转移所有权；任何动词都不转移所有权。
    //  configured   owner thread only。
    //               读取时点：prepare() 入口决定走哪条拒绝路径。
    //               快照归属：不属于任何投影或快照；载体是自持有的值类型，不从会话拷贝状态。
    //               Reset clears the flag; successful typed operations publish it atomically.
    //               Typed configure publishes true only after validation and owning storage
    //               succeed.
    //  prepared     owner thread only。
    //               读取时点：prepare() 的原子性断言；submit/advance/query/snapshot/seek/reset 的
    //               阶段判定；hasPreparedState()。
    //               快照归属：不属于任何投影或快照。
    //               Reset clears the flag; successful typed operations publish it atomically.
    //               Typed prepare/recover publish prepared only with a valid kernel.
    core::ThreadChecker owner;
    std::shared_ptr<detail::PublicationLifetime> publication =
        std::make_shared<detail::PublicationLifetime>();
    ExecutionMode mode;
    bool configured;
    bool prepared;
    // Legacy and v3 state are mutually exclusive; the mode is the single source of that choice.
    std::optional<SessionConfiguration> configuration;
    std::unique_ptr<detail::ExecutionKernel> kernel;
    std::optional<runtime::SessionConfiguration> runtimeConfiguration;
    std::optional<runtime::AdvanceKernel> advanceKernel;
};

JudgementSession::JudgementSession(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

JudgementSession::~JudgementSession() noexcept = default;

JudgementSession::JudgementSession(JudgementSession&& other) noexcept = default;

auto JudgementSession::operator=(JudgementSession&& other) noexcept -> JudgementSession& = default;

void JudgementSession::assertUsable() const noexcept {
    assert(impl_ != nullptr && "a moved-from judgement session must not be used");
    impl_->owner.assertCurrent();
}

auto JudgementSession::create() -> core::Result<JudgementSession> {
    //  空会话不持有任何判定状态、不打开设备、不需要 GPU / 窗口 / 音频 / 渲染后端，
    // Typed configuration and execution are separate supported overloads.
    auto impl = std::make_unique<Impl>();
    return JudgementSession{std::move(impl)};
}

auto JudgementSession::configure() -> core::Result<void> {
    assertUsable();

    //  拒绝的 configure 不发布任何东西：它不进入 configured 阶段，因此不存在半配置会话。
    // The typed overload accepts explicit configuration; this legacy overload still refuses.
    return core::unexpected(legacyEntryError(kConfigurePath));
}

auto JudgementSession::prepare() -> core::Result<void> {
    assertUsable();

    //  原子性不变量（断言层面）：下面两条路径都不写任何状态，因此拒绝的 prepare 不产生半准备会话。
    if (!impl_->configured) {
        //  ABI 生命周期顺序为 create configuration -> prepare；未配置的会话在读取或写入任何
        //  prepared 内容之前就拒绝。

        return core::unexpected(lifecycleOrderError(kPreparePath));
    }

    // A configured typed session still cannot use the parameterless legacy prepare verb.

    return core::unexpected(legacyEntryError(kPreparePath));
}

auto JudgementSession::submit() -> core::Result<void> {
    assertUsable();

    //  运行期不可变性（断言层面）：进入 prepared 阶段的唯一入口是 prepare，而它稳定拒绝；
    //  因此 requirement 集合、preparedGrace、仲裁策略与 Interface 投影在运行期不可能被修改。
    //  类型层面的形式：它们没有 setter、没有非 const 访问器、也没有任何动词参数。

    if (!impl_->prepared) {
        return core::unexpected(lifecycleOrderError(kSubmitPath));
    }

    // Typed prepare can reach this state; only the legacy parameterless submit is refused.
    return core::unexpected(legacyEntryError(kSubmitPath));
}

auto JudgementSession::advance() -> core::Result<void> {
    assertUsable();

    if (!impl_->prepared) {
        return core::unexpected(lifecycleOrderError(kAdvancePath));
    }

    return core::unexpected(legacyEntryError(kAdvancePath));
}

auto JudgementSession::query() const -> core::Result<JudgementProjection> {
    assertUsable();

    if (impl_->kernel) {
        return JudgementProjection{impl_->kernel->query()};
    }
    if (impl_->mode == Impl::ExecutionMode::runtime) {
        return core::unexpected(legacyEntryError(kQueryPath));
    }

    //  读取动词是 const 限定的：类型层面不存在经由读取修改会话的路径。

    if (!impl_->prepared) {
        return core::unexpected(lifecycleOrderError(kQueryPath));
    }

    return core::unexpected(rejection("judgement.session.execution_state_unavailable",
                                      kCapabilityDisabledCategory,
                                      "the judgement execution state is unavailable", kQueryPath));
}

auto JudgementSession::snapshot() const -> core::Result<SnapshotPayload> try {
    assertUsable();

    if (!impl_->prepared) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }

    if (impl_->mode == Impl::ExecutionMode::runtime) {
        if (!impl_->advanceKernel) {
            return core::unexpected(lifecycleOrderError(kSnapshotPath));
        }
        auto value = impl_->advanceKernel->captureSnapshot();
        if (!value) {
            return core::unexpected(value.error());
        }
        return SnapshotPayload{std::make_shared<const detail::SnapshotStorage>(std::move(*value))};
    }
    if (!impl_->kernel) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }
    auto value = impl_->kernel->snapshot();
    if (!value) {
        return core::unexpected(value.error());
    }
    return SnapshotPayload{std::move(*value)};
} catch (const std::exception&) {
    return core::unexpected(
        recoveryError("snapshot_allocation_failed", "the snapshot allocation failed"));
}

auto JudgementSession::seek() -> core::Result<void> {
    assertUsable();

    if (!impl_->prepared) {
        return core::unexpected(lifecycleOrderError(kSeekPath));
    }

    return core::unexpected(legacyEntryError(kSeekPath));
}

auto JudgementSession::reset() -> core::Result<void> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    impl_->kernel.reset();
    impl_->advanceKernel.reset();
    impl_->configuration.reset();
    impl_->runtimeConfiguration.reset();
    impl_->mode = Impl::ExecutionMode::none;
    impl_->configured = false;
    impl_->prepared = false;
    return {};
}

auto JudgementSession::configure(const SessionConfiguration& configuration)
    -> core::Result<void> try {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->configured || impl_->prepared) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kConfigurePath));
    }
    auto valid = detail::validateSessionConfiguration(configuration);
    if (!valid) {
        return core::unexpected(valid.error());
    }
    auto owned = configuration;
    impl_->configuration = std::move(owned);
    impl_->mode = Impl::ExecutionMode::legacy;
    impl_->configured = true;
    return {};
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid", "invalid_relation",
                                      "configuration storage allocation failed", kConfigurePath));
}

auto JudgementSession::configure(const runtime::SessionConfiguration& configuration)
    -> core::Result<void> try {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->configured || impl_->prepared) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kConfigurePath));
    }
    if (configuration.legacyRulesetToken.has_value()) {
        return core::unexpected(
            rejection("judgement.execution.relation_invalid", kInvalidRelationCategory,
                      "the v3 session refuses a legacy ruleset", kConfigurePath));
    }
    auto owned = configuration;
    impl_->runtimeConfiguration = std::move(owned);
    impl_->mode = Impl::ExecutionMode::runtime;
    impl_->configured = true;
    return {};
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid", "invalid_relation",
                                      "configuration storage allocation failed", kConfigurePath));
}

auto JudgementSession::prepare(const PreparedGameplay& prepared) -> core::Result<void> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (!impl_->configured || impl_->prepared || impl_->mode != Impl::ExecutionMode::legacy) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kPreparePath));
    }
    auto kernel = detail::ExecutionKernel::prepare(*impl_->configuration, prepared);
    if (!kernel) {
        return core::unexpected(kernel.error());
    }
    impl_->kernel = std::move(*kernel);
    impl_->mode = Impl::ExecutionMode::legacy;
    impl_->prepared = true;
    return {};
}

auto JudgementSession::prepare(const runtime::PreparedGameplay& prepared, RunKey run)
    -> core::Result<void> try {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (!impl_->configured || impl_->prepared || impl_->mode != Impl::ExecutionMode::runtime ||
        !impl_->runtimeConfiguration) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kPreparePath));
    }
    auto kernel = runtime::AdvanceKernel::prepare(*impl_->runtimeConfiguration, prepared, run);
    if (!kernel) {
        return core::unexpected(kernel.error());
    }
    impl_->advanceKernel = std::move(*kernel);
    impl_->prepared = true;
    return {};
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid", "invalid_relation",
                                      "advance preparation allocation failed", kPreparePath));
}

auto JudgementSession::submit(std::vector<ClockedIngress> batch)
    -> core::Result<std::vector<InputReceiptPending>> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode == Impl::ExecutionMode::runtime) {
        return core::unexpected(legacyEntryError(kSubmitPath));
    }
    if (!impl_->kernel) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kSubmitPath));
    }
    return impl_->kernel->submit(std::move(batch));
}

auto JudgementSession::controlRpa(const RpaControlRecord& control) -> core::Result<void> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode == Impl::ExecutionMode::runtime)
        return core::unexpected(legacyEntryError("controlRpa"));
    if (!impl_->kernel)
        return core::unexpected(lifecycleOrderError("controlRpa"));
    return impl_->kernel->controlRpa(control);
}

auto JudgementSession::advance(Tick horizon, bool controlDrain)
    -> core::Result<JudgementProjection> {
    internal::pd::Timer measurement{internal::pd::Stage::judgement};
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode == Impl::ExecutionMode::runtime) {
        return core::unexpected(legacyEntryError(kAdvancePath));
    }
    if (!impl_->kernel) {
        return core::unexpected(rejection("judgement.session.lifecycle_order",
                                          kInvalidRelationCategory, kLifecycleOrderSummary,
                                          kAdvancePath));
    }
    auto result = impl_->kernel->advance(horizon, controlDrain);
    if (!result) {
        return core::unexpected(result.error());
    }
    return JudgementProjection{impl_->kernel->query()};
}

auto JudgementSession::advance(Tick horizon, RunKey run, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceOutcome> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode != Impl::ExecutionMode::runtime || !impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kAdvancePath));
    }
    auto summary = impl_->advanceKernel->advance(horizon, run, slots);
    if (!summary)
        return core::unexpected(summary.error());
    return runtime::toAdvanceOutcome(*summary, run);
}

auto JudgementSession::advanceStopCut(const runtime::StopCut& cut, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceOutcome> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode != Impl::ExecutionMode::runtime || !impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kAdvancePath));
    }
    auto summary = impl_->advanceKernel->advanceStopCut(cut, slots);
    if (!summary)
        return core::unexpected(summary.error());
    return runtime::toAdvanceOutcome(*summary, cut.run);
}

auto JudgementSession::advanceToFrontier(Tick frontier, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceOutcome> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode != Impl::ExecutionMode::runtime || !impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kAdvancePath));
    }
    auto summary = impl_->advanceKernel->advanceToFrontier(frontier, slots);
    if (!summary)
        return core::unexpected(summary.error());
    return runtime::toAdvanceOutcome(*summary, impl_->advanceKernel->run());
}

auto JudgementSession::resumeSeal(RunKey run, Tick cut, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceOutcome> {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->mode != Impl::ExecutionMode::runtime || !impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kAdvancePath));
    }
    auto summary = impl_->advanceKernel->resumeSeal(run, cut, slots);
    if (!summary)
        return core::unexpected(summary.error());
    return runtime::toAdvanceOutcome(*summary, run);
}

auto JudgementProjection::kernelView() const noexcept -> const KernelProjection& {
    assert(storage_);
    return storage_->projection;
}

auto detail::KernelTestAccess::duringMutation(JudgementSession& session,
                                              const std::function<void()>& check)
    -> core::Result<void> {
    auto mutation = detail::beginPublicationMutation(session.impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    check();
    return {};
}
auto detail::KernelTestAccess::inject(JudgementSession& session, KernelTestControls controls)
    -> core::Result<void> {
    auto mutation = detail::beginPublicationMutation(session.impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    session.assertUsable();
    if (!session.impl_->kernel) {
        return core::unexpected(lifecycleOrderError(kPreparePath));
    }
    return session.impl_->kernel->inject(std::move(controls));
}

auto detail::KernelTestAccess::injectAdvance(JudgementSession& session, std::uint8_t point,
                                             std::size_t sealOrdinal, std::function<void()> atSeal)
    -> core::Result<void> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    auto mutation = detail::beginPublicationMutation(session.impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kAdvancePath));
    }
    runtime::detail::AdvanceTestControls controls;
    controls.point = static_cast<runtime::detail::AdvanceFaultPoint>(point);
    controls.sealOrdinal = sealOrdinal;
    controls.atSeal = std::move(atSeal);
    runtime::detail::AdvanceTestAccess::inject(*session.impl_->advanceKernel, std::move(controls));
    return {};
}

auto detail::KernelTestAccess::snapshotValue(SnapshotDTO dto, RecoveryInputs inputs)
    -> SnapshotPayload {
    return SnapshotPayload{std::make_shared<const detail::SnapshotStorage>(
        std::move(dto), std::make_shared<const RecoveryInputs>(std::move(inputs)))};
}

auto detail::KernelTestAccess::captureDTO(const JudgementSession& session)
    -> core::Result<SnapshotDTO> {
    session.assertUsable();
    if (!session.impl_->kernel) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }
    auto state = session.impl_->kernel->captureState();
    if (!state) {
        return core::unexpected(state.error());
    }
    return (*state)->dto.value();
}
auto detail::KernelTestAccess::visibleSignalCount(const JudgementSession& session, Tick tick)
    -> std::size_t {
    session.assertUsable();
    return session.impl_->kernel ? session.impl_->kernel->visibleSignalCount(tick) : 0;
}

auto JudgementSession::submitCanonical(std::vector<CanonicalInput> batch)
    -> core::Result<std::vector<InputReceiptPending>> try {
    assertUsable();
    if (impl_->mode == Impl::ExecutionMode::runtime) {
        auto receipts = detail::SessionAccess::receiveCanonicalBatch(*this, batch);
        if (!receipts)
            return core::unexpected(receipts.error());
        return runtimeReceipts(batch, *receipts);
    }
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    if (!impl_->kernel) {
        return core::unexpected(lifecycleOrderError(kSubmitPath));
    }
    return impl_->kernel->submitCanonical(std::move(batch));
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid", "invalid_relation",
                                      "canonical submission allocation failed", kSubmitPath));
}
auto JudgementSession::archive() const -> core::Result<ReplayArchive> try {
    assertUsable();
    if (impl_->mode == Impl::ExecutionMode::runtime) {
        return core::unexpected(codecVersionUnsupported(kQueryPath));
    }
    if (!impl_->kernel) {
        return core::unexpected(lifecycleOrderError(kQueryPath));
    }
    if (!impl_->kernel->canArchive()) {
        return core::unexpected(lifecycleOrderError(kQueryPath));
    }
    return impl_->kernel->archive();
} catch (const std::exception&) {
    return core::unexpected(rejection("replay.state_invalid", "invalid_relation",
                                      "Archive allocation failed", kQueryPath));
}
auto JudgementSession::evaluateReplay(const ReplayArchive& archive)
    -> core::Result<ReplayEvaluation> {
    return detail::ExecutionKernel::evaluate(archive);
}
auto SnapshotDTO::empty() -> const SnapshotDTO& {
    static const SnapshotDTO value{};
    return value;
}
auto SnapshotPayload::state() const noexcept -> const SnapshotDTO& {
    if (!storage_ || !storage_->dto)
        return SnapshotDTO::empty();
    return *storage_->dto;
}
auto SnapshotPayload::hasLegacyState() const noexcept -> bool {
    return storage_ && storage_->dto.has_value();
}
auto SnapshotPayload::isRuntimeV3() const noexcept -> bool {
    return storage_ && storage_->isRuntimeV3();
}
auto JudgementSession::recover(const SnapshotPayload& value, const RecoveryInputs& inputs)
    -> core::Result<JudgementSession> try {
    if (!value.storage_)
        return core::unexpected(recoveryError("snapshot_missing", "the snapshot is empty"));
    if (value.storage_->isRuntimeV3()) {
        if (!value.storage_->advance)
            return core::unexpected(lifecycleOrderError(kSnapshotPath));
        if (!inputs.run)
            return core::unexpected(
                recoveryError("run_missing", "v3 recovery requires the bound run key"));
        if (*inputs.run != value.storage_->advance->run())
            return core::unexpected(
                recoveryError("run_mismatch", "the recovery run key does not match the snapshot"));
        return core::unexpected(recoveryError(
            "runtime_recovery_inputs_required",
            "v3 recovery must carry the runtime prepared identity and session configuration"));
    }
    if (!value.storage_->dto)
        return core::unexpected(
            recoveryError("snapshot_invalid", "the snapshot has no legacy DTO"));
    auto kernel = detail::ExecutionKernel::restore(*value.storage_, inputs);
    if (!kernel) {
        return core::unexpected(kernel.error());
    }
    auto result = create();
    if (!result) {
        return core::unexpected(result.error());
    }
    result->impl_->kernel = std::move(*kernel);
    result->impl_->configuration = inputs.configuration;
    result->impl_->mode = JudgementSession::Impl::ExecutionMode::legacy;
    result->impl_->configured = true;
    result->impl_->prepared = true;
    return std::move(*result);
} catch (const std::exception&) {
    return core::unexpected(rejection("snapshot.state_invalid", "invalid_relation",
                                      "recovery allocation failed", kSnapshotPath));
}

auto JudgementSession::recover(const SnapshotPayload& value, const RuntimeRecoveryInputs& inputs)
    -> core::Result<JudgementSession> try {
    if (!value.storage_) {
        return core::unexpected(recoveryError("snapshot_missing", "the snapshot is empty"));
    }
    auto valid = validateRuntimeRecovery(*value.storage_, inputs);
    if (!valid) {
        return core::unexpected(valid.error());
    }
    auto kernel = value.storage_->advance->cloneForRecovery();
    if (!kernel) {
        return core::unexpected(kernel.error());
    }
    auto result = create();
    if (!result) {
        return core::unexpected(result.error());
    }
    result->impl_->advanceKernel = std::move(*kernel);
    result->impl_->runtimeConfiguration = inputs.configuration;
    result->impl_->mode = JudgementSession::Impl::ExecutionMode::runtime;
    result->impl_->configured = true;
    result->impl_->prepared = true;
    return std::move(*result);
} catch (const std::exception&) {
    return core::unexpected(
        recoveryError("allocation_failed", "runtime recovery allocation failed"));
}

auto JudgementSession::restore(const SnapshotPayload& value, const RecoveryInputs& inputs)
    -> core::Result<void> try {
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (impl_->kernel && impl_->kernel->query()->projection.state == KernelSessionState::Faulted) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }
    if (impl_->advanceKernel &&
        impl_->advanceKernel->state() == runtime::AdvanceSessionState::faulted) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }
    if (!value.storage_)
        return core::unexpected(recoveryError("snapshot_missing", "the snapshot is empty"));
    const bool runtimeSnapshot = value.storage_->isRuntimeV3();
    if (runtimeSnapshot != (impl_->mode == Impl::ExecutionMode::runtime))
        return core::unexpected(
            recoveryError("mode_mismatch", "the snapshot and target session use different modes"));
    if (runtimeSnapshot) {
        if (!impl_->prepared || !impl_->advanceKernel || !value.storage_->advance)
            return core::unexpected(lifecycleOrderError(kSnapshotPath));
        const auto& target = *impl_->advanceKernel;
        const auto& source = *value.storage_->advance;
        if (target.run() != source.run())
            return core::unexpected(
                recoveryError("run_mismatch", "the target run does not match the snapshot"));
        if (target.preparedIdentity() != source.preparedIdentity())
            return core::unexpected(
                recoveryError("identity_mismatch", "the target prepared identity differs"));
        const auto targetReplay = target.replay();
        const auto sourceReplay = source.replay();
        if (targetReplay.completed || targetReplay.receiveClosed)
            return core::unexpected(
                recoveryError("target_terminal", "the target session is terminal"));
        if ((!sourceReplay.frontier && targetReplay.frontier) ||
            (sourceReplay.frontier && targetReplay.frontier &&
             *sourceReplay.frontier < *targetReplay.frontier))
            return core::unexpected(
                recoveryError("frontier_reversed", "the snapshot frontier precedes the target"));
        if ((!sourceReplay.acceptedThrough && targetReplay.acceptedThrough) ||
            (sourceReplay.acceptedThrough && targetReplay.acceptedThrough &&
             *sourceReplay.acceptedThrough < *targetReplay.acceptedThrough) ||
            sourceReplay.records.size() < targetReplay.records.size())
            return core::unexpected(
                recoveryError("history_reversed", "the snapshot history precedes the target"));
    }
    auto candidate = recover(value, inputs);
    if (!candidate) {
        return core::unexpected(candidate.error());
    }
    impl_.swap(candidate->impl_);
    return {};
} catch (const std::exception&) {
    return core::unexpected(
        recoveryError("restore_allocation_failed", "the restore allocation failed"));
}

auto JudgementSession::restore(const SnapshotPayload& value, const RuntimeRecoveryInputs& inputs)
    -> core::Result<void> try {
    if (!impl_ || !impl_->owner.isCurrent()) {
        return core::unexpected(ownerAccessError());
    }
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation) {
        return core::unexpected(std::move(mutation.error()));
    }
    if (impl_->mode != Impl::ExecutionMode::runtime || !impl_->prepared || !impl_->advanceKernel) {
        return core::unexpected(lifecycleOrderError(kSnapshotPath));
    }
    if (!value.storage_ || !value.storage_->isRuntimeV3() || !value.storage_->advance) {
        return core::unexpected(
            recoveryError("mode_mismatch", "the snapshot is not a runtime v3 snapshot"));
    }
    auto valid = validateRuntimeRecovery(*value.storage_, inputs);
    if (!valid) {
        return core::unexpected(valid.error());
    }
    const auto& target = *impl_->advanceKernel;
    const auto& source = *value.storage_->advance;
    if (target.run() != source.run()) {
        return core::unexpected(
            recoveryError("run_mismatch", "the target run does not match the snapshot"));
    }
    if (target.preparedIdentity() != source.preparedIdentity()) {
        return core::unexpected(
            recoveryError("identity_mismatch", "the target prepared identity differs"));
    }
    if (!target.sessionConfiguration() || !source.sessionConfiguration() ||
        !(*target.sessionConfiguration() == *source.sessionConfiguration())) {
        return core::unexpected(recoveryError(
            "configuration_mismatch", "the target configuration differs from the snapshot"));
    }
    const auto targetReplay = target.replay();
    const auto sourceReplay = source.replay();
    if (targetReplay.completed || targetReplay.receiveClosed) {
        return core::unexpected(recoveryError("target_terminal", "the target session is terminal"));
    }
    if ((!sourceReplay.frontier && targetReplay.frontier) ||
        (sourceReplay.frontier && targetReplay.frontier &&
         *sourceReplay.frontier < *targetReplay.frontier)) {
        return core::unexpected(
            recoveryError("frontier_reversed", "the snapshot frontier precedes the target"));
    }
    if (targetReplay.nextSequence > sourceReplay.nextSequence) {
        return core::unexpected(
            recoveryError("history_reversed", "the target sequence is ahead of the snapshot"));
    }
    if (targetReplay.records.size() > sourceReplay.records.size() ||
        !std::equal(targetReplay.records.begin(), targetReplay.records.end(),
                    sourceReplay.records.begin())) {
        return core::unexpected(recoveryError(
            "history_reversed", "the target ingress history is not the snapshot prefix"));
    }
    if (targetReplay.events.size() > sourceReplay.events.size() ||
        !std::equal(targetReplay.events.begin(), targetReplay.events.end(),
                    sourceReplay.events.begin())) {
        return core::unexpected(recoveryError(
            "history_reversed", "the target settlement history is ahead of the snapshot"));
    }
    auto candidate = recover(value, inputs);
    if (!candidate) {
        return core::unexpected(candidate.error());
    }
    impl_.swap(candidate->impl_);
    return {};
} catch (const std::exception&) {
    return core::unexpected(
        recoveryError("restore_allocation_failed", "the restore allocation failed"));
}

auto JudgementSession::checkpoint(const ReplayArchive& archive, Tick horizon)
    -> core::Result<ReplayCheckpoint> try {
    if (archive.dependencies().run)
        return core::unexpected(codecVersionUnsupported(kSeekPath));
    const auto cut = replayCutAt(archive, horizon);
    auto candidate = detail::ExecutionKernel::seekCandidate(archive, horizon, nullptr, &cut);
    if (!candidate) {
        return core::unexpected(candidate.error());
    }
    auto state = (*candidate)->snapshot();
    if (!state) {
        return core::unexpected(state.error());
    }
    ReplayCheckpoint checkpoint{archive, cut, horizon,
                                std::shared_ptr<const SnapshotDTO>{*state, &(*state)->dto.value()}};
    checkpoint.certificate_ =
        (*candidate)->checkpointCertificate(archive, cut, horizon, checkpoint.state);
    return checkpoint;
} catch (const std::exception&) {
    return core::unexpected(rejection("replay.state_invalid", "invalid_relation",
                                      "checkpoint allocation failed", kSeekPath));
}
auto JudgementSession::seek(const ReplayArchive& archive, Tick horizon) -> core::Result<void> {
    return seek(archive, horizon, replayCutAt(archive, horizon));
}
auto JudgementSession::seek(const ReplayArchive& archive, Tick horizon, const ReplayCut& cut,
                            std::span<const ReplayCheckpoint> checkpoints)
    -> core::Result<void> try {
    if (archive.dependencies().run)
        return core::unexpected(codecVersionUnsupported(kSeekPath));
    auto mutation = detail::beginPublicationMutation(impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    assertUsable();
    if (!impl_->kernel ||
        impl_->kernel->query()->projection.state != KernelSessionState::Prepared) {
        return core::unexpected(lifecycleOrderError(kSeekPath));
    }
    if (auto identity =
            validateSeekIdentity(impl_->kernel->query()->projection.judgementIdentity, archive);
        !identity)
        return core::unexpected(identity.error());
    auto candidate =
        detail::ExecutionKernel::seekCandidate(archive, horizon, nullptr, &cut, checkpoints);
    if (!candidate) {
        return core::unexpected(candidate.error());
    }
    auto config = archive.dependencies().configuration;
    impl_->kernel = std::move(*candidate);
    impl_->configuration = std::move(config);
    return {};
} catch (const std::exception&) {
    return core::unexpected(
        rejection("replay.state_invalid", "invalid_relation", "Seek allocation failed", kSeekPath));
}

auto JudgementSession::forkForSeek(const ReplayArchive& archive, Tick horizon, const ReplayCut& cut,
                                   std::span<const ReplayCheckpoint> checkpoints) const
    -> core::Result<JudgementSession> try {
    if (archive.dependencies().run)
        return core::unexpected(codecVersionUnsupported(kSeekPath));
    assertUsable();
    if (!impl_->kernel || impl_->kernel->query()->projection.state != KernelSessionState::Prepared)
        return core::unexpected(lifecycleOrderError(kSeekPath));
    if (auto identity =
            validateSeekIdentity(impl_->kernel->query()->projection.judgementIdentity, archive);
        !identity)
        return core::unexpected(identity.error());
    auto kernel =
        detail::ExecutionKernel::seekCandidate(archive, horizon, nullptr, &cut, checkpoints);
    if (!kernel)
        return core::unexpected(kernel.error());
    auto candidate = create();
    if (!candidate)
        return core::unexpected(candidate.error());
    candidate->impl_->configuration = archive.dependencies().configuration;
    candidate->impl_->configured = true;
    candidate->impl_->prepared = true;
    candidate->impl_->kernel = std::move(*kernel);
    return std::move(*candidate);
} catch (const std::exception&) {
    return core::unexpected(
        rejection("replay.state_invalid", "invalid_relation", "Seek allocation failed", kSeekPath));
}

auto detail::KernelTestAccess::certifiedPrefixRecords(const JudgementSession& session)
    -> std::uint64_t {
    session.assertUsable();
    return session.impl_->kernel ? session.impl_->kernel->certifiedPrefixRecords() : 0;
}
auto detail::KernelTestAccess::nativePrefixRecords(const JudgementSession& session)
    -> std::uint64_t {
    session.assertUsable();
    return session.impl_->kernel ? session.impl_->kernel->nativePrefixRecords() : 0;
}

auto detail::PublicationAccess::scope(const JudgementSession& session)
    -> core::Result<std::shared_ptr<const std::uint8_t>> {
    if (!session.impl_ || !session.impl_->publication->owner.isCurrent())
        return core::unexpected(publicationError("wrong owner or moved session"));
    if (session.impl_->publication->mutating || !session.impl_->kernel)
        return core::unexpected(publicationError("reentry or unprepared session"));
    return session.impl_->kernel->query()->projection.runScope;
}
auto detail::PublicationAccess::readSince(const JudgementSession& session,
                                          const std::shared_ptr<const std::uint8_t>& expectedScope,
                                          std::uint64_t from) -> core::Result<PublicationRead> {
    auto actual = scope(session);
    if (!actual)
        return core::unexpected(std::move(actual.error()));
    auto& lifetime = *session.impl_->publication;
    if (lifetime.reading)
        return core::unexpected(publicationError("publication read reentry"));
    if (!expectedScope || *actual != expectedScope)
        return core::unexpected(publicationError("publication scope mismatch"));
    const auto& p = session.impl_->kernel->query()->projection;
    const auto publishable = p.fold ? p.fold->factCursor : p.sealedFactCursor;
    if (from > publishable || publishable > p.sealedFactCursor ||
        p.sealedFactCursor > p.facts.size())
        return core::unexpected(publicationError("publication cursor outside committed prefix"));
    PublicationMetadata metadata{p.judgementIdentity,
                                 p.runScope,
                                 lifetime.epoch,
                                 from,
                                 p.sealedFactCursor,
                                 publishable,
                                 p.processedFrontier,
                                 p.kernelWorkTick,
                                 p.fold ? p.fold->workTick : std::nullopt,
                                 p.rpa ? p.rpa->foldedControlCount : 0,
                                 p.fold.has_value(),
                                 p.state != KernelSessionState::Faulted && !p.faultStage &&
                                     !p.faultDiagnostic,
                                 p.rpa.has_value(),
                                 p.faultStage,
                                 p.faultDiagnostic ? &*p.faultDiagnostic : nullptr};
    lifetime.reading = true;
    return PublicationRead{session.impl_->publication, &p, std::move(metadata)};
}

auto detail::SessionAccess::receiveCanonicalBatch(JudgementSession& session,
                                                  std::vector<CanonicalInput>& batch)
    -> core::Result<std::vector<runtime::IngressReceipt>> try {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    auto mutation = detail::beginPublicationMutation(session.impl_->publication);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kSubmitPath));
    }
    std::vector<runtime::TickRecord> records;
    records.reserve(batch.size());
    for (const auto& input : batch) {
        if (input.key.sourceLocalPosition) {
            return core::unexpected(rejection(
                "judgement.execution.relation_invalid", kInvalidRelationCategory,
                "the pure tick v3 session does not accept occurrence input", kSubmitPath));
        }
        records.push_back(runtime::TickRecord{
            input.key.observationTick.tick(),
            input.key.domainToken,
            input.key.sourceClass,
            input.key.channelToken,
            runtimeInputAction(input.key.action),
            input.key.amount,
        });
    }
    auto receipts = session.impl_->advanceKernel->receiveCanonicalBatch(records);
    if (!receipts)
        return core::unexpected(receipts.error());
    if (receipts->size() != batch.size()) {
        return core::unexpected(recoveryError("ingress_receipt_count_mismatch",
                                              "the kernel returned a partial ingress batch"));
    }
    for (std::size_t index = 0; index < batch.size(); ++index)
        batch[index].sequence = IngressSequence{(*receipts)[index].sequence.value()};
    return receipts;
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid",
                                      kInvalidRelationCategory,
                                      "canonical submission allocation failed", kSubmitPath));
}

auto detail::SessionAccess::run(const JudgementSession& session) -> core::Result<RunKey> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->run();
}

auto detail::SessionAccess::preparedIdentity(const JudgementSession& session)
    -> core::Result<std::string_view> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->preparedIdentity();
}

auto detail::SessionAccess::settlementCapacity(const JudgementSession& session)
    -> core::Result<std::size_t> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->settlementCapacity();
}

auto detail::SessionAccess::dictionary(const JudgementSession& session)
    -> core::Result<const SettlementDictionary*> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return &session.impl_->advanceKernel->dictionary();
}

auto detail::SessionAccess::acceptedIngressThrough(const JudgementSession& session)
    -> core::Result<std::optional<runtime::IngressSequence>> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->acceptedIngressThrough();
}

auto detail::SessionAccess::nextSequence(const JudgementSession& session)
    -> core::Result<runtime::IngressSequence> {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->nextSequence();
}

auto detail::SessionAccess::replay(const JudgementSession& session)
    -> core::Result<runtime::ReplaySnapshot> try {
    if (!session.impl_ || !session.impl_->owner.isCurrent())
        return core::unexpected(ownerAccessError());
    if (session.impl_->mode != JudgementSession::Impl::ExecutionMode::runtime ||
        !session.impl_->advanceKernel) {
        return core::unexpected(runtimeModeError(kQueryPath));
    }
    return session.impl_->advanceKernel->replay();
} catch (const std::exception&) {
    return core::unexpected(rejection("judgement.execution.relation_invalid", "invalid_relation",
                                      "advance replay allocation failed", kQueryPath));
}

auto detail::SessionAccess::runtimeMode(const JudgementSession& session) -> bool {
    return session.impl_ && session.impl_->mode == JudgementSession::Impl::ExecutionMode::runtime &&
           session.impl_->advanceKernel.has_value();
}

auto detail::SessionAccess::runtimeRpa(const JudgementSession& session) -> bool {
    if (!SessionAccess::runtimeMode(session))
        return false;
    const auto& configuration = session.impl_->advanceKernel->sessionConfiguration();
    return configuration &&
           configuration->executionProfileToken == "gameplay.execution.t4-k4.rpa.v1";
}

auto detail::receiveCanonicalBatch(JudgementSession& session, std::vector<CanonicalInput>& batch)
    -> core::Result<std::vector<runtime::IngressReceipt>> {
    return SessionAccess::receiveCanonicalBatch(session, batch);
}

auto JudgementSession::hasPreparedState() const noexcept -> bool {
    assertUsable();
    return impl_->prepared;
}

// Immutable projection storage is shared independently of the session lifetime.
JudgementProjection::JudgementProjection(
    std::shared_ptr<const detail::ProjectionStorage> storage) noexcept
    : storage_(std::move(storage)) {}

SnapshotPayload::SnapshotPayload(std::shared_ptr<const detail::SnapshotStorage> storage) noexcept
    : storage_(std::move(storage)) {}

} // namespace cuexis::judgement
