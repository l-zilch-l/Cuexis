#include "../../app/execution_host/audio_worker.hpp"
#include "../audio/fake_audio_transport.hpp"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

using namespace cuexis;
using namespace cuexis::playback::detail;
namespace {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto receive(AudioWorker& worker, std::uint64_t id) -> AudioWorkerReply {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (std::chrono::steady_clock::now() < deadline) {
        auto result = worker.poll(id);
        REQUIRE(result);
        if (*result) {
            REQUIRE(**result);
            auto reply = std::move(***result);
            REQUIRE(worker.acknowledge(id));
            return reply;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    FAIL("Audio owner did not publish a terminal reply");
}
#endif
struct Device final : OwnedAudioDevice {
    explicit Device(audio::AudioClipStore& store, std::atomic<unsigned>& destroyed,
                    bool sampled = false)
        : inner(store), destroyed(destroyed), owner(std::this_thread::get_id()), sampled(sampled) {}
    ~Device() override {
        if (owner != std::this_thread::get_id())
            std::terminate();
        ++destroyed;
    }
    auto transport() noexcept -> audio::IAudioTransport& override {
        return inner;
    }
    auto isolateCallbacks() -> core::Result<bool> override {
        return true;
    }
    auto recheckDevice() -> core::Result<void> override {
        return {};
    }
    auto clockObservation() const noexcept -> std::optional<OwnedAudioClockObservation> override {
        if (!sampled)
            return {};
        return OwnedAudioClockObservation{inner.snapshot(), 123, 48000, 7};
    }
    test_support::FakeAudioTransport inner;
    std::atomic<unsigned>& destroyed;
    std::thread::id owner;
    bool sampled;
};
enum class DeviceOperation : std::uint8_t { create, stop, isolate, unload, destroy };
struct DeviceOperationRecord final {
    DeviceOperation operation;
    unsigned instance;
    std::thread::id thread;
};
class DeviceOperationLog final {
  public:
    void record(DeviceOperation operation, unsigned instance) {
        std::lock_guard lock{mutex_};
        entries_.push_back({operation, instance, std::this_thread::get_id()});
    }
    [[nodiscard]] auto snapshot() const -> std::vector<DeviceOperationRecord> {
        std::lock_guard lock{mutex_};
        return entries_;
    }
    [[nodiscard]] auto count(DeviceOperation operation) const -> std::size_t {
        std::lock_guard lock{mutex_};
        std::size_t result = 0;
        for (const auto& entry : entries_)
            if (entry.operation == operation)
                ++result;
        return result;
    }

  private:
    mutable std::mutex mutex_;
    std::vector<DeviceOperationRecord> entries_;
};
struct DeviceFaults final {
    std::atomic<int> isolateErrors{};
    std::atomic<int> unloadFailures{};
};
auto takeFailure(std::atomic<int>& remaining) noexcept -> bool {
    auto value = remaining.load(std::memory_order_acquire);
    while (value > 0 &&
           !remaining.compare_exchange_weak(value, value - 1, std::memory_order_acq_rel,
                                            std::memory_order_acquire)) {
    }
    return value > 0;
}
class DeviceOperationGate final {
  public:
    void arm() {
        std::lock_guard lock{mutex_};
        armed_ = true;
        entered_ = false;
        released_ = false;
        expired_ = false;
    }
    void waitIfArmed() {
        std::unique_lock lock{mutex_};
        if (!armed_)
            return;
        entered_ = true;
        changed_.notify_all();
        if (!changed_.wait_for(lock, std::chrono::seconds{10}, [&] { return released_; }))
            expired_ = true;
        armed_ = false;
    }
    [[nodiscard]] auto waitEntered(std::chrono::milliseconds timeout) -> bool {
        std::unique_lock lock{mutex_};
        return changed_.wait_for(lock, timeout, [&] { return entered_; });
    }
    void release() {
        std::lock_guard lock{mutex_};
        released_ = true;
        changed_.notify_all();
    }
    [[nodiscard]] auto expired() const -> bool {
        std::lock_guard lock{mutex_};
        return expired_;
    }

  private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    bool armed_{}, entered_{}, released_{}, expired_{};
};
struct GateRelease final {
    DeviceOperationGate& gate;
    ~GateRelease() {
        gate.release();
    }
};
class RecordingTransport final : public audio::IAudioTransport {
  public:
    RecordingTransport(audio::AudioClipStore& store, DeviceOperationLog& operations,
                       unsigned instance, DeviceFaults& faults)
        : inner_(store), operations_(operations), instance_(instance), faults_(faults) {}
    ~RecordingTransport() override = default;
    auto load(audio::AudioClipHandle handle) -> core::Result<void> override {
        return inner_.load(handle);
    }
    auto play() -> core::Result<void> override {
        return inner_.play();
    }
    auto pause() -> core::Result<void> override {
        return inner_.pause();
    }
    auto stop() -> core::Result<void> override {
        operations_.record(DeviceOperation::stop, instance_);
        return inner_.stop();
    }
    auto seekMs(double positionMs) -> core::Result<void> override {
        return inner_.seekMs(positionMs);
    }
    auto unload() -> core::Result<void> override {
        operations_.record(DeviceOperation::unload, instance_);
        if (takeFailure(faults_.unloadFailures))
            return core::unexpected(
                core::Error{"probe.unload_failed", "Injected device unload failure"});
        return inner_.unload();
    }
    auto service() -> core::Result<void> override {
        return inner_.service();
    }
    [[nodiscard]] auto snapshot() const noexcept -> audio::AudioClockSnapshot override {
        return inner_.snapshot();
    }
    [[nodiscard]] auto metrics() const noexcept -> audio::AudioMetricsSnapshot override {
        return inner_.metrics();
    }
    [[nodiscard]] auto effectiveSettings() const noexcept
        -> audio::EffectiveAudioSettings override {
        return inner_.effectiveSettings();
    }

  private:
    test_support::FakeAudioTransport inner_;
    DeviceOperationLog& operations_;
    unsigned instance_;
    DeviceFaults& faults_;
};
class RecordingDevice final : public OwnedAudioDevice {
  public:
    RecordingDevice(audio::AudioClipStore& store, DeviceOperationLog& operations,
                    DeviceOperationGate& gate, DeviceFaults& faults, unsigned instance)
        : transport_(store, operations, instance, faults), operations_(operations), gate_(gate),
          faults_(faults), instance_(instance), owner_(std::this_thread::get_id()) {
        operations_.record(DeviceOperation::create, instance_);
    }
    ~RecordingDevice() override {
        if (owner_ != std::this_thread::get_id())
            std::terminate();
        gate_.waitIfArmed();
        operations_.record(DeviceOperation::destroy, instance_);
    }
    auto transport() noexcept -> audio::IAudioTransport& override {
        return transport_;
    }
    auto isolateCallbacks() -> core::Result<bool> override {
        operations_.record(DeviceOperation::isolate, instance_);
        if (takeFailure(faults_.isolateErrors))
            return core::unexpected(
                core::Error{"probe.isolate_failed", "Injected device isolation failure"});
        return true;
    }
    auto recheckDevice() -> core::Result<void> override {
        return {};
    }
    [[nodiscard]] auto ownerThread() const noexcept -> std::thread::id {
        return owner_;
    }

  private:
    RecordingTransport transport_;
    DeviceOperationLog& operations_;
    DeviceOperationGate& gate_;
    DeviceFaults& faults_;
    unsigned instance_;
    std::thread::id owner_;
};
auto ordinaryProductionOptions() -> AudioWorkerOptions {
    AudioWorkerOptions options;
    options.ordinaryPlayback = true;
    options.openDeviceOnStart = false;
    options.testOnly = false;
    options.timeDomain = 7;
    options.capacity = 16;
    options.controlReserve = 4;
    options.clipLimits.maxClips = 16;
    return options;
}
auto makeWorkerCommand(AudioWorkerCommandKind kind) -> AudioWorkerCommand {
    AudioWorkerCommand command;
    command.kind = kind;
    return command;
}
template <class Operation>
auto ordinaryOperationCommand(Operation&& operation) -> AudioWorkerCommand {
    auto command = makeWorkerCommand(AudioWorkerCommandKind::ordinaryOperation);
    command.ordinaryOperation = std::forward<Operation>(operation);
    return command;
}
void shutdownAndJoin(AudioWorker& worker) {
    worker.requestShutdown();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (!worker.exited() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    REQUIRE(worker.exited());
    REQUIRE(worker.joinExited());
}
auto finishReply(AudioWorker& worker, std::uint64_t id) -> core::Result<AudioWorkerReply> {
    worker.waitForReply(id, std::chrono::seconds{3});
    auto first = worker.poll(id);
    REQUIRE(first);
    REQUIRE(*first);
    auto second = worker.poll(id);
    REQUIRE(second);
    REQUIRE(*second);
    CHECK((*first)->has_value() == (*second)->has_value());
    REQUIRE(worker.acknowledge(id));
    auto secondAck = worker.acknowledge(id);
    REQUIRE_FALSE(secondAck);
    CHECK(secondAck.error().code() == "host.rpa.context_stale");
    auto afterAck = worker.poll(id);
    REQUIRE_FALSE(afterAck);
    CHECK(afterAck.error().code() == "host.rpa.context_stale");
    return std::move(**first);
}
auto finishRequest(AudioWorker& worker, std::uint64_t id) -> core::Result<AudioWorkerReply> {
    auto reply = finishReply(worker, id);
    REQUIRE(reply);
    return reply;
}
auto makePlayingRecordingDevice(audio::AudioClipStore& store, DeviceOperationLog& operations,
                                DeviceOperationGate& gate, DeviceFaults& faults, unsigned instance)
    -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
    auto device = std::make_unique<RecordingDevice>(store, operations, gate, faults, instance);
    auto clip = audio::AudioClip::create(48000, 1, std::vector<float>(480));
    if (!clip)
        return core::unexpected(std::move(clip.error()));
    auto handle = store.registerClip(std::move(*clip));
    if (!handle)
        return core::unexpected(std::move(handle.error()));
    auto& transport = device->transport();
    if (auto loaded = transport.load(*handle); !loaded)
        return core::unexpected(std::move(loaded.error()));
    if (auto played = transport.play(); !played)
        return core::unexpected(std::move(played.error()));
    return std::unique_ptr<OwnedAudioDevice>{std::move(device)};
}
void checkOperationSequence(const std::vector<DeviceOperationRecord>& entries,
                            const std::vector<std::pair<DeviceOperation, unsigned>>& expected,
                            std::thread::id caller) {
    REQUIRE(entries.size() == expected.size());
    for (std::size_t index = 0; index < expected.size(); ++index) {
        INFO("device operation " << index);
        CHECK(entries[index].operation == expected[index].first);
        CHECK(entries[index].instance == expected[index].second);
        CHECK(entries[index].thread != caller);
    }
}
} // namespace
TEST_CASE("Audio publication preserves device observation time across service polls", "[rpa][b5]") {
    AudioWorkerOptions options;
    options.testOnly = true;
    options.sessionScope = 1;
    options.timeDomain = 1;
    options.capacity = 16;
    options.controlReserve = 4;
    std::atomic<unsigned> destroyed{};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            return std::unique_ptr<OwnedAudioDevice>{
                std::make_unique<Device>(store, destroyed, true)};
        },
        [](std::span<const std::byte>) -> core::Result<audio::AudioClip> {
            return audio::AudioClip::create(48000, 1, std::vector<float>(48000));
        });
    REQUIRE(worker);
    // The worker publishes once per service interval from its own thread. Two fixed 20 ms
    // sleeps made this case fail under parallel CTest load when the new thread had not been
    // scheduled yet (both snapshots still sequence 0); the invariant under test is sequence
    // monotonicity plus the preserved observation fields, not how fast a thread starts.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    AudioPublication before{};
    while (before.sequence == 0) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        auto current = (*worker)->publication();
        REQUIRE(current);
        before = *current;
        if (before.sequence == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    AudioPublication after = before;
    while (after.sequence == before.sequence) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        auto current = (*worker)->publication();
        REQUIRE(current);
        after = *current;
        if (after.sequence == before.sequence)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    CHECK(after.sequence > before.sequence);
    CHECK(before.sampleMonotonicUs == 123);
    CHECK(after.sampleMonotonicUs == 123);
    CHECK(after.maximumPresentedFrame == 48000);
    CHECK(after.errorBoundUs == 7);
    (*worker)->requestShutdown();
    while (!(*worker)->exited() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    REQUIRE((*worker)->joinExited());
    CHECK(destroyed == 1);
}
TEST_CASE("B5 owner channel reserves control and reply slots in FIFO order", "[rpa][b5]") {
    OwnerChannel<int, int> channel{3, 1};
    auto first = channel.post(10, false);
    auto second = channel.post(20, false);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE_FALSE(channel.post(30, false));
    auto control = channel.post(40, true);
    REQUIRE(control);
    REQUIRE_FALSE(channel.ack(*first));
    for (const auto expected : {10, 20, 40}) {
        auto job = channel.take();
        REQUIRE(job);
        REQUIRE(job->second == expected);
        channel.complete(job->first, core::Result<int>{expected + 1});
    }
    REQUIRE_FALSE(channel.post(50, true));
    auto reply = channel.poll(*first);
    REQUIRE(reply);
    REQUIRE(*reply);
    REQUIRE(**reply);
    REQUIRE(***reply == 11);
    REQUIRE(channel.ack(*first));
    REQUIRE(channel.post(50, false));
    channel.complete(*second, core::Result<int>{22});
    REQUIRE(channel.fault() == OwnerChannel<int, int>::Fault::conflict);
    REQUIRE_FALSE(channel.post(60, false));
    REQUIRE(channel.ack(*control));
    REQUIRE(channel.post(70, true));
    channel.closeAdmission();
    REQUIRE_FALSE(channel.post(80, true));
}
TEST_CASE("B5 owner channel waitFor returns promptly when admission is already closed",
          "[rpa][b5]") {
    OwnerChannel<int, int> channel{2, 0};
    channel.closeAdmission();
    const auto started = std::chrono::steady_clock::now();
    channel.waitFor(std::chrono::milliseconds{5'000});
    const auto elapsed = std::chrono::steady_clock::now() - started;
    CHECK(elapsed < std::chrono::milliseconds{1'000});
}
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
TEST_CASE("B5 audio service owns device decode and publication without render drive", "[rpa][b5]") {
    AudioWorkerOptions options;
    options.testOnly = true;
    options.sessionScope = 1;
    options.timeDomain = 77;
    options.capacity = 32;
    options.controlReserve = 8;
    std::atomic<unsigned> destroyed{};
    std::atomic<bool> decodeOnWorker{};
    const auto main = std::this_thread::get_id();
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            return std::unique_ptr<OwnedAudioDevice>{std::make_unique<Device>(store, destroyed)};
        },
        [&](std::span<const std::byte>) -> core::Result<audio::AudioClip> {
            decodeOnWorker.store(std::this_thread::get_id() != main);
            return audio::AudioClip::create(48000, 1, std::vector<float>(48000));
        });
    REQUIRE(worker);
    AudioWorkerCommand decode;
    decode.kind = AudioWorkerCommandKind::decode;
    decode.candidateId = 1;
    decode.encoded = {std::byte{1}};
    auto decodedId = (*worker)->post(decode, false);
    REQUIRE(decodedId);
    auto decoded = receive(**worker, *decodedId);
    REQUIRE(decoded.clip);
    REQUIRE(decodeOnWorker.load());
    auto duplicateId = (*worker)->post(decode, false);
    REQUIRE(duplicateId);
    REQUIRE(receive(**worker, *duplicateId).clip == decoded.clip);
    AudioWorkerCommand command;
    command.kind = AudioWorkerCommandKind::prepare;
    command.step.key = {1, 1, Participant::audio, StepPhase::prepare, 0};
    command.step.target.context.sessionScope = 1;
    command.step.target.context.controlSequence = 1;
    command.step.target.candidateId = 1;
    command.step.target.audioClip = decoded.clip;
    command.step.target.audioPositionMs = 0;
    auto preparedId = (*worker)->post(command, false);
    REQUIRE(preparedId);
    REQUIRE(receive(**worker, *preparedId).step->status == StepStatus::applied);
    command.kind = AudioWorkerCommandKind::activate;
    command.step.key.phase = StepPhase::activate;
    auto activatedId = (*worker)->post(command, false);
    REQUIRE(activatedId);
    REQUIRE(receive(**worker, *activatedId).step->status == StepStatus::applied);
    auto before = (*worker)->publication();
    REQUIRE(before);
    std::this_thread::sleep_for(std::chrono::milliseconds{40});
    auto after = (*worker)->publication();
    REQUIRE(after);
    REQUIRE(after->sequence > before->sequence);
    REQUIRE(after->metrics.serviceCount > before->metrics.serviceCount);
    REQUIRE(after->timeDomain == 77);
    REQUIRE(after->sampleMonotonicUs >= before->sampleMonotonicUs);
    REQUIRE_FALSE(after->serviceError);
    REQUIRE(after->fault == AudioPublication::Fault::none);
    command.kind = AudioWorkerCommandKind::prepareActive;
    command.step.key.operationId = 2;
    command.step.target.expectedGeneration = 1;
    command.step.target.context.controlSequence = 2;
    command.step.key.phase = StepPhase::prepare;
    auto playingPrepare = (*worker)->post(command, false);
    REQUIRE(playingPrepare);
    REQUIRE(receive(**worker, *playingPrepare).step->status == StepStatus::rejectedNotApplied);
    command.step.key.operationId = 3;
    command.step.target.context.controlSequence = 3;
    command.step.key.phase = StepPhase::fence;
    command.kind = AudioWorkerCommandKind::fence;
    auto fenced = (*worker)->post(command, true);
    REQUIRE(fenced);
    REQUIRE(receive(**worker, *fenced).step->status == StepStatus::applied);
    command.step.key.operationId = 4;
    command.step.target.context.controlSequence = 4;
    command.step.key.phase = StepPhase::prepare;
    command.kind = AudioWorkerCommandKind::prepareActive;
    auto preparedActive = (*worker)->post(command, false);
    REQUIRE(preparedActive);
    const auto readiness = receive(**worker, *preparedActive);
    REQUIRE(readiness.step->status == StepStatus::applied);
    REQUIRE(readiness.step->effects.generation == 1);
    command.step.key.operationId = 5;
    command.step.target.context.controlSequence = 5;
    for (const auto phase :
         {StepPhase::stop, StepPhase::isolate, StepPhase::retire, StepPhase::close}) {
        command.step.key.phase = phase;
        command.kind = phase == StepPhase::stop      ? AudioWorkerCommandKind::stop
                       : phase == StepPhase::isolate ? AudioWorkerCommandKind::isolate
                       : phase == StepPhase::retire  ? AudioWorkerCommandKind::retire
                                                     : AudioWorkerCommandKind::close;
        auto id = (*worker)->post(command, true);
        REQUIRE(id);
        auto reply = receive(**worker, *id);
        REQUIRE(reply.step);
        REQUIRE(reply.step->status == StepStatus::applied);
        if (phase == StepPhase::retire)
            REQUIRE(reply.step->effects.referencesReleased);
    }
    (*worker)->requestShutdown();
    for (unsigned i = 0; i < 1000 && !(*worker)->exited(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    REQUIRE((*worker)->exited());
    REQUIRE((*worker)->joinExited());
    REQUIRE(destroyed.load() == 1);
    REQUIRE_FALSE((*worker)->post(command, true));
}
TEST_CASE("B5 candidate AudioOwner rejects ordinary device commands",
          "[rpa][b5][device][candidate]") {
    AudioWorkerOptions options;
    options.testOnly = true;
    options.sessionScope = 1;
    options.timeDomain = 77;
    options.capacity = 32;
    options.controlReserve = 8;
    std::atomic<unsigned> destroyed{};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            return std::unique_ptr<OwnedAudioDevice>{std::make_unique<Device>(store, destroyed)};
        },
        [](std::span<const std::byte>) -> core::Result<audio::AudioClip> {
            return audio::AudioClip::create(48000, 1, std::vector<float>(48));
        });
    REQUIRE(worker);
    AudioWorkerCommand decode;
    decode.kind = AudioWorkerCommandKind::decode;
    decode.candidateId = 1;
    decode.encoded = {std::byte{1}};
    auto decodedId = (*worker)->post(std::move(decode), false);
    REQUIRE(decodedId);
    auto decoded = receive(**worker, *decodedId);
    REQUIRE(decoded.clip);
    CHECK(destroyed.load() == 0);

    std::atomic<bool> ordinaryRan{};
    auto ordinaryId =
        (*worker)->post(ordinaryOperationCommand(
                            [&](OwnedAudioDevice&, audio::AudioClipStore&) -> core::Result<void> {
                                ordinaryRan.store(true);
                                return {};
                            }),
                        false);
    REQUIRE(ordinaryId);
    auto ordinaryReply = finishReply(**worker, *ordinaryId);
    REQUIRE_FALSE(ordinaryReply);
    CHECK(ordinaryReply.error().code() == "host.rpa.context_stale");
    CHECK_FALSE(ordinaryRan.load());
    for (const auto kind :
         {AudioWorkerCommandKind::openDevice, AudioWorkerCommandKind::replaceDevice,
          AudioWorkerCommandKind::recycleDevice}) {
        auto id = (*worker)->post(makeWorkerCommand(kind), false);
        REQUIRE(id);
        auto reply = finishReply(**worker, *id);
        REQUIRE_FALSE(reply);
        CHECK(reply.error().code() == "host.rpa.context_stale");
    }
    CHECK(destroyed.load() == 0);
    shutdownAndJoin(**worker);
    CHECK(destroyed.load() == 1);
}
TEST_CASE("B5 candidate command reply refreshes device publication immediately",
          "[rpa][b5][candidate][publication]") {
    AudioWorkerOptions options;
    options.testOnly = true;
    options.sessionScope = 1;
    options.timeDomain = 77;
    options.capacity = 32;
    options.controlReserve = 8;
    // Keep periodic sampling out of the observation window so a missing command publication
    // cannot be repaired by a later service tick.
    options.serviceInterval = std::chrono::milliseconds{3'600'000};
    std::atomic<unsigned> destroyed{};
    std::atomic<Device*> device{nullptr};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            auto opened = std::make_unique<Device>(store, destroyed);
            device.store(opened.get(), std::memory_order_release);
            return std::unique_ptr<OwnedAudioDevice>{std::move(opened)};
        },
        [](std::span<const std::byte>) -> core::Result<audio::AudioClip> {
            return audio::AudioClip::create(48000, 1, std::vector<float>(48000));
        });
    REQUIRE(worker);

    AudioWorkerCommand decode;
    decode.kind = AudioWorkerCommandKind::decode;
    decode.candidateId = 1;
    decode.encoded = {std::byte{1}};
    auto decodedId = (*worker)->post(std::move(decode), false);
    REQUIRE(decodedId);
    auto decoded = finishReply(**worker, *decodedId);
    REQUIRE(decoded);
    REQUIRE(decoded->clip);

    AudioWorkerCommand command;
    command.kind = AudioWorkerCommandKind::prepare;
    command.step.key = {1, 1, Participant::audio, StepPhase::prepare, 0};
    command.step.target.context.sessionScope = 1;
    command.step.target.context.controlSequence = 1;
    command.step.target.candidateId = 1;
    command.step.target.audioClip = *decoded->clip;
    command.step.target.audioPositionMs = 0;
    auto preparedId = (*worker)->post(command, false);
    REQUIRE(preparedId);
    auto prepared = finishReply(**worker, *preparedId);
    REQUIRE(prepared);
    REQUIRE(prepared->step);
    REQUIRE(prepared->step->status == StepStatus::applied);

    auto* controlled = device.load(std::memory_order_acquire);
    REQUIRE(controlled != nullptr);
    // The prepare reply is only produced after the worker's startup service tick has advanced
    // nextService by the one-hour interval, so no periodic sample can mask a missing publish.
    auto beforeActivate = (*worker)->publication();
    REQUIRE(beforeActivate);
    REQUIRE(beforeActivate->sequence > 0);
    CHECK(beforeActivate->clock.source.state == audio::PlaybackState::Empty);

    const auto postAndCheck = [&](AudioWorkerCommand candidate, std::uint64_t beforeSequence,
                                  audio::PlaybackState expectedState, bool control) {
        auto posted = (*worker)->post(std::move(candidate), control);
        REQUIRE(posted);
        (*worker)->waitForReply(*posted, std::chrono::seconds{3});
        auto polled = (*worker)->poll(*posted);
        REQUIRE(polled);
        REQUIRE(*polled);
        auto reply = std::move(**polled);
        // Read publication immediately after observing the terminal reply, before any ACK or wait.
        auto published = (*worker)->publication();
        REQUIRE(reply);
        REQUIRE(reply->step);
        REQUIRE(reply->step->status == StepStatus::applied);
        REQUIRE(published);
        const auto actual = controlled->transport().snapshot();
        CHECK(actual.source.state == expectedState);
        CHECK(published->sequence > beforeSequence);
        CHECK(published->clock.source.state == actual.source.state);
        CHECK(published->clock.source.positionMs == actual.source.positionMs);
        CHECK(published->clock.source.discontinuityId == actual.source.discontinuityId);
        CHECK(published->clock.presentedFrame == actual.presentedFrame);
        CHECK(published->clock.sampleRate == actual.sampleRate);
        CHECK(published->clock.estimatedOutputLatencyMs == actual.estimatedOutputLatencyMs);
        REQUIRE((*worker)->acknowledge(*posted));
    };

    command.kind = AudioWorkerCommandKind::activate;
    command.step.key.phase = StepPhase::activate;
    postAndCheck(command, beforeActivate->sequence, audio::PlaybackState::Playing, false);

    auto beforePause = (*worker)->publication();
    REQUIRE(beforePause);
    CHECK(beforePause->clock.source.state == audio::PlaybackState::Playing);
    command.kind = AudioWorkerCommandKind::fence;
    command.step.key.operationId = 2;
    command.step.key.phase = StepPhase::fence;
    command.step.target.context.controlSequence = 2;
    command.step.target.expectedGeneration = 1;
    postAndCheck(command, beforePause->sequence, audio::PlaybackState::Paused, true);

    auto beforeReactivate = (*worker)->publication();
    REQUIRE(beforeReactivate);
    CHECK(beforeReactivate->clock.source.state == audio::PlaybackState::Paused);
    command.kind = AudioWorkerCommandKind::activate;
    command.step.key.operationId = 3;
    command.step.key.phase = StepPhase::activate;
    command.step.target.context.controlSequence = 3;
    postAndCheck(command, beforeReactivate->sequence, audio::PlaybackState::Playing, false);

    (*worker)->requestShutdown();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (!(*worker)->exited() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    REQUIRE((*worker)->exited());
    REQUIRE((*worker)->joinExited());
    CHECK(destroyed.load() == 1);
}
#endif
TEST_CASE("B5 audio factory exception retires its local device before exit publication",
          "[rpa][b5]") {
    AudioWorkerOptions options;
    options.testOnly = true;
    options.sessionScope = 1;
    options.timeDomain = 1;
    options.capacity = 16;
    options.controlReserve = 4;
    std::atomic<unsigned> destroyed{};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            auto device = std::make_unique<Device>(store, destroyed);
            throw std::runtime_error{"Injected factory failure after local device creation"};
        },
        [](std::span<const std::byte>) {
            return audio::AudioClip::create(48000, 1, std::vector<float>(48));
        });
    REQUIRE(worker);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (!(*worker)->exited() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    REQUIRE((*worker)->exited());
    REQUIRE(destroyed.load() == 1);
    auto published = (*worker)->publication();
    REQUIRE(published);
    REQUIRE(published->fault == AudioPublication::Fault::allocation);
    REQUIRE(published->serviceError);
    REQUIRE((*worker)->joinExited());
    REQUIRE_FALSE((*worker)->post({}, true));
}
TEST_CASE("B5 ordinary production worker orders device lifecycle without blocking the caller",
          "[rpa][b5][device]") {
    const auto options = ordinaryProductionOptions();
    const auto caller = std::this_thread::get_id();
    DeviceOperationLog operations;
    DeviceOperationGate gate;
    DeviceFaults faults;
    unsigned created = 0;
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            gate.waitIfArmed();
            return makePlayingRecordingDevice(store, operations, gate, faults, created++);
        },
        AudioWorker::DecodeClip{});
    REQUIRE(worker);
    REQUIRE(operations.count(DeviceOperation::create) == 0);

    std::optional<core::Result<std::uint64_t>> requestId;
    std::optional<core::Result<std::optional<core::Result<AudioWorkerReply>>>> pending;
    bool entered = false;
    {
        gate.arm();
        GateRelease release{gate};
        requestId.emplace(
            (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false));
        entered = *requestId && gate.waitEntered(std::chrono::seconds{3});
        if (entered)
            pending = (*worker)->poll(**requestId);
        gate.release();
    }
    REQUIRE(requestId);
    REQUIRE(*requestId);
    REQUIRE(entered);
    CHECK_FALSE(gate.expired());
    REQUIRE(pending);
    REQUIRE(pending->has_value());
    CHECK_FALSE(**pending);
    auto opened = finishRequest(**worker, **requestId);
    REQUIRE(opened);
    REQUIRE(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::destroy) == 0);

    requestId.reset();
    pending.reset();
    entered = false;
    {
        gate.arm();
        GateRelease release{gate};
        requestId.emplace(
            (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::replaceDevice), false));
        entered = *requestId && gate.waitEntered(std::chrono::seconds{3});
        if (entered)
            pending = (*worker)->poll(**requestId);
        gate.release();
    }
    REQUIRE(requestId);
    REQUIRE(*requestId);
    REQUIRE(entered);
    CHECK_FALSE(gate.expired());
    REQUIRE(pending);
    REQUIRE(pending->has_value());
    CHECK_FALSE(**pending);
    auto replaced = finishRequest(**worker, **requestId);
    REQUIRE(replaced);
    const auto afterReplace = operations.snapshot();
    const std::vector<std::pair<DeviceOperation, unsigned>> expectedReplace{
        {DeviceOperation::create, 0}, {DeviceOperation::stop, 0},    {DeviceOperation::isolate, 0},
        {DeviceOperation::unload, 0}, {DeviceOperation::destroy, 0}, {DeviceOperation::create, 1}};
    checkOperationSequence(afterReplace, expectedReplace, caller);

    requestId.reset();
    pending.reset();
    entered = false;
    {
        gate.arm();
        GateRelease release{gate};
        requestId.emplace(
            (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false));
        entered = *requestId && gate.waitEntered(std::chrono::seconds{3});
        if (entered)
            pending = (*worker)->poll(**requestId);
        gate.release();
    }
    REQUIRE(requestId);
    REQUIRE(*requestId);
    REQUIRE(entered);
    CHECK_FALSE(gate.expired());
    REQUIRE(pending);
    REQUIRE(pending->has_value());
    CHECK_FALSE(**pending);
    auto recycled = finishRequest(**worker, **requestId);
    REQUIRE(recycled);

    const auto entries = operations.snapshot();
    const std::vector<std::pair<DeviceOperation, unsigned>> expectedLifecycle{
        {DeviceOperation::create, 0}, {DeviceOperation::stop, 0},    {DeviceOperation::isolate, 0},
        {DeviceOperation::unload, 0}, {DeviceOperation::destroy, 0}, {DeviceOperation::create, 1},
        {DeviceOperation::stop, 1},   {DeviceOperation::isolate, 1}, {DeviceOperation::unload, 1},
        {DeviceOperation::destroy, 1}};
    checkOperationSequence(entries, expectedLifecycle, caller);
    for (unsigned instance = 0; instance < 2; ++instance) {
        std::optional<std::thread::id> thread;
        for (const auto& entry : entries) {
            if (entry.instance != instance)
                continue;
            if (!thread)
                thread = entry.thread;
            CHECK(entry.thread == *thread);
        }
        REQUIRE(thread);
    }

    (*worker)->requestShutdown();
    CHECK((*worker)->admissionClosed());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{3};
    while (!(*worker)->exited() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    REQUIRE((*worker)->exited());
    REQUIRE((*worker)->joinExited());
    CHECK(operations.count(DeviceOperation::create) == 2);
    CHECK(operations.count(DeviceOperation::destroy) == 2);
}
TEST_CASE("B5 ordinary production worker holds device requests through matching ACK",
          "[rpa][b5][device][ordinary]") {
    const auto options = ordinaryProductionOptions();
    const auto caller = std::this_thread::get_id();
    DeviceOperationLog operations;
    DeviceOperationGate gate;
    DeviceFaults faults;
    unsigned created = 0;
    std::atomic<const OwnedAudioDevice*> liveDevice{nullptr};
    std::atomic<bool> operationRan{};
    std::atomic<unsigned> operationCount{};
    std::atomic<bool> operationOnWorker{};
    std::atomic<bool> operationSawDevice{};
    std::atomic<bool> rejectedOperationRan{};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            auto opened = makePlayingRecordingDevice(store, operations, gate, faults, created++);
            if (!opened)
                return core::unexpected(std::move(opened.error()));
            liveDevice.store((*opened).get(), std::memory_order_release);
            return std::unique_ptr<OwnedAudioDevice>{std::move(*opened)};
        },
        AudioWorker::DecodeClip{});
    REQUIRE(worker);

    auto openId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(openId);
    auto overlapWhileOpen =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE_FALSE(overlapWhileOpen);
    CHECK(overlapWhileOpen.error().code() == "host.rpa.control_pending");
    (*worker)->waitForReply(*openId, std::chrono::seconds{3});
    auto openPoll = (*worker)->poll(*openId);
    REQUIRE(openPoll);
    REQUIRE(*openPoll);
    REQUIRE((*openPoll)->has_value());

    auto wrongAck = (*worker)->acknowledge(*openId + 1000);
    REQUIRE_FALSE(wrongAck);
    CHECK(wrongAck.error().code() == "host.rpa.context_stale");
    auto rejectedAfterWrongAck =
        (*worker)->post(ordinaryOperationCommand(
                            [&](OwnedAudioDevice&, audio::AudioClipStore&) -> core::Result<void> {
                                rejectedOperationRan.store(true);
                                return {};
                            }),
                        false);
    REQUIRE_FALSE(rejectedAfterWrongAck);
    CHECK(rejectedAfterWrongAck.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(rejectedOperationRan.load());

    REQUIRE((*worker)->acknowledge(*openId));
    auto afterOpenAck = (*worker)->poll(*openId);
    REQUIRE_FALSE(afterOpenAck);
    CHECK(afterOpenAck.error().code() == "host.rpa.context_stale");

    auto operationId = (*worker)->post(
        ordinaryOperationCommand(
            [&](OwnedAudioDevice& device, audio::AudioClipStore&) -> core::Result<void> {
                operationRan.store(true);
                operationCount.fetch_add(1);
                operationSawDevice.store(&device == liveDevice.load(std::memory_order_acquire));
                operationOnWorker.store(std::this_thread::get_id() != caller &&
                                        std::this_thread::get_id() ==
                                            static_cast<RecordingDevice&>(device).ownerThread());
                return device.recheckDevice();
            }),
        false);
    REQUIRE(operationId);
    auto overlapWhileOperation =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE_FALSE(overlapWhileOperation);
    CHECK(overlapWhileOperation.error().code() == "host.rpa.control_pending");
    (*worker)->waitForReply(*operationId, std::chrono::seconds{3});
    auto firstPoll = (*worker)->poll(*operationId);
    REQUIRE(firstPoll);
    REQUIRE(*firstPoll);
    REQUIRE((*firstPoll)->has_value());
    auto secondPoll = (*worker)->poll(*operationId);
    REQUIRE(secondPoll);
    REQUIRE(*secondPoll);
    REQUIRE((*secondPoll)->has_value());
    auto overlapBeforeAck =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE_FALSE(overlapBeforeAck);
    CHECK(overlapBeforeAck.error().code() == "host.rpa.control_pending");
    REQUIRE((*worker)->acknowledge(*operationId));

    auto recycleId =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE(recycleId);
    auto recycled = finishRequest(**worker, *recycleId);
    REQUIRE(recycled);
    CHECK(operationRan.load());
    CHECK(operationCount.load() == 1);
    CHECK(operationOnWorker.load());
    CHECK(operationSawDevice.load());
    CHECK_FALSE(rejectedOperationRan.load());

    const auto entries = operations.snapshot();
    const std::vector<std::pair<DeviceOperation, unsigned>> expected{{DeviceOperation::create, 0},
                                                                     {DeviceOperation::stop, 0},
                                                                     {DeviceOperation::isolate, 0},
                                                                     {DeviceOperation::unload, 0},
                                                                     {DeviceOperation::destroy, 0}};
    checkOperationSequence(entries, expected, caller);

    std::atomic<bool> noDeviceOperationRan{};
    auto noDeviceId =
        (*worker)->post(ordinaryOperationCommand(
                            [&](OwnedAudioDevice&, audio::AudioClipStore&) -> core::Result<void> {
                                noDeviceOperationRan.store(true);
                                return {};
                            }),
                        false);
    REQUIRE(noDeviceId);
    auto noDeviceReply = finishReply(**worker, *noDeviceId);
    REQUIRE_FALSE(noDeviceReply);
    CHECK(noDeviceReply.error().code() == "host.rpa.context_stale");
    CHECK_FALSE(noDeviceOperationRan.load());
    shutdownAndJoin(**worker);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
}
TEST_CASE("B5 ordinary production worker retires before factory failure and retries open",
          "[rpa][b5][device][fault]") {
    const auto options = ordinaryProductionOptions();
    const auto caller = std::this_thread::get_id();
    DeviceOperationLog operations;
    DeviceOperationGate gate;
    DeviceFaults faults;
    unsigned created = 0;
    std::atomic<unsigned> attempts{};
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            const auto attempt = attempts.fetch_add(1) + 1;
            if (attempt == 1 || attempt == 3) {
                return core::unexpected(
                    core::Error{"probe.factory_failed", "Injected device factory failure"});
            }
            return makePlayingRecordingDevice(store, operations, gate, faults, created++);
        },
        AudioWorker::DecodeClip{});
    REQUIRE(worker);

    auto failedOpenId =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(failedOpenId);
    auto failedOpen = finishReply(**worker, *failedOpenId);
    REQUIRE_FALSE(failedOpen);
    CHECK(failedOpen.error().code() == "probe.factory_failed");
    auto failedOpenPublication = (*worker)->publication();
    REQUIRE(failedOpenPublication);
    CHECK(failedOpenPublication->fault == AudioPublication::Fault::device);
    REQUIRE(failedOpenPublication->serviceError);
    CHECK(failedOpenPublication->serviceError->code() == "probe.factory_failed");
    CHECK(operations.count(DeviceOperation::create) == 0);
    CHECK(attempts.load() == 1);

    auto openId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(openId);
    auto opened = finishRequest(**worker, *openId);
    REQUIRE(opened);
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::destroy) == 0);
    auto healthyPublication = (*worker)->publication();
    REQUIRE(healthyPublication);
    CHECK(healthyPublication->fault == AudioPublication::Fault::none);
    CHECK_FALSE(healthyPublication->serviceError);

    auto failedReplaceId =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::replaceDevice), false);
    REQUIRE(failedReplaceId);
    auto failedReplace = finishReply(**worker, *failedReplaceId);
    REQUIRE_FALSE(failedReplace);
    CHECK(failedReplace.error().code() == "probe.factory_failed");
    auto failedReplacePublication = (*worker)->publication();
    REQUIRE(failedReplacePublication);
    CHECK(failedReplacePublication->fault == AudioPublication::Fault::device);
    REQUIRE(failedReplacePublication->serviceError);
    CHECK(failedReplacePublication->serviceError->code() == "probe.factory_failed");
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
    const auto retiredEntries = operations.snapshot();
    const std::vector<std::pair<DeviceOperation, unsigned>> expectedRetired{
        {DeviceOperation::create, 0},
        {DeviceOperation::stop, 0},
        {DeviceOperation::isolate, 0},
        {DeviceOperation::unload, 0},
        {DeviceOperation::destroy, 0}};
    checkOperationSequence(retiredEntries, expectedRetired, caller);

    auto reopenedId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(reopenedId);
    auto reopened = finishRequest(**worker, *reopenedId);
    REQUIRE(reopened);
    CHECK(attempts.load() == 4);
    CHECK(operations.count(DeviceOperation::create) == 2);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
    shutdownAndJoin(**worker);
    CHECK(operations.count(DeviceOperation::destroy) == 2);
}
TEST_CASE("B5 ordinary production worker retains device after cleanup failure and retries",
          "[rpa][b5][device][fault]") {
    const auto options = ordinaryProductionOptions();
    DeviceOperationLog operations;
    DeviceOperationGate gate;
    DeviceFaults faults;
    unsigned created = 0;
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            return makePlayingRecordingDevice(store, operations, gate, faults, created++);
        },
        AudioWorker::DecodeClip{});
    REQUIRE(worker);
    auto openId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(openId);
    auto opened = finishRequest(**worker, *openId);
    REQUIRE(opened);

    faults.isolateErrors.store(1);
    auto isolateFailureId =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE(isolateFailureId);
    auto isolateFailure = finishReply(**worker, *isolateFailureId);
    REQUIRE_FALSE(isolateFailure);
    CHECK(isolateFailure.error().code() == "probe.isolate_failed");
    auto isolatePublication = (*worker)->publication();
    REQUIRE(isolatePublication);
    CHECK(isolatePublication->fault == AudioPublication::Fault::device);
    REQUIRE(isolatePublication->serviceError);
    CHECK(isolatePublication->serviceError->code() == "probe.isolate_failed");
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::unload) == 0);
    CHECK(operations.count(DeviceOperation::destroy) == 0);

    faults.unloadFailures.store(1);
    auto unloadFailureId =
        (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE(unloadFailureId);
    auto unloadFailure = finishReply(**worker, *unloadFailureId);
    REQUIRE_FALSE(unloadFailure);
    CHECK(unloadFailure.error().code() == "probe.unload_failed");
    auto unloadPublication = (*worker)->publication();
    REQUIRE(unloadPublication);
    CHECK(unloadPublication->fault == AudioPublication::Fault::device);
    REQUIRE(unloadPublication->serviceError);
    CHECK(unloadPublication->serviceError->code() == "probe.unload_failed");
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::unload) == 1);
    CHECK(operations.count(DeviceOperation::destroy) == 0);

    auto retryId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::recycleDevice), false);
    REQUIRE(retryId);
    auto retried = finishRequest(**worker, *retryId);
    REQUIRE(retried);
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::unload) == 2);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
    shutdownAndJoin(**worker);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
}
TEST_CASE("B5 ordinary production worker publishes fault when shutdown cleanup fails",
          "[rpa][b5][device][fault]") {
    const auto options = ordinaryProductionOptions();
    DeviceOperationLog operations;
    DeviceOperationGate gate;
    DeviceFaults faults;
    unsigned created = 0;
    auto worker = AudioWorker::start(
        options,
        [&](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
            return makePlayingRecordingDevice(store, operations, gate, faults, created++);
        },
        AudioWorker::DecodeClip{});
    REQUIRE(worker);
    auto openId = (*worker)->post(makeWorkerCommand(AudioWorkerCommandKind::openDevice), false);
    REQUIRE(openId);
    auto opened = finishRequest(**worker, *openId);
    REQUIRE(opened);

    faults.unloadFailures.store(1);
    shutdownAndJoin(**worker);
    auto publication = (*worker)->publication();
    REQUIRE(publication);
    CHECK(publication->fault == AudioPublication::Fault::device);
    REQUIRE(publication->serviceError);
    CHECK(publication->serviceError->code() == "probe.unload_failed");
    CHECK(operations.count(DeviceOperation::create) == 1);
    CHECK(operations.count(DeviceOperation::unload) == 1);
    CHECK(operations.count(DeviceOperation::destroy) == 1);
}
