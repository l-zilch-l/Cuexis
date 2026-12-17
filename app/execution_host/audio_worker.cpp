#include "audio_worker.hpp"
#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string>

namespace cuexis::playback::detail {
namespace {
auto error(const char* code) -> core::Error {
    return {std::string{"host.rpa."} + code, "Audio worker rejected operation"};
}
auto nowUs() noexcept -> std::int64_t {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
auto retireDevice(OwnedAudioDevice& device) -> core::Result<void> {
    auto& transport = device.transport();
    const auto playbackState = transport.snapshot().source.state;
    if (playbackState != audio::PlaybackState::Empty &&
        playbackState != audio::PlaybackState::Error) {
        if (auto stopped = transport.stop(); !stopped)
            return core::unexpected(std::move(stopped.error()));
    }
    auto isolated = device.isolateCallbacks();
    if (!isolated)
        return core::unexpected(std::move(isolated.error()));
    if (!*isolated)
        return core::unexpected(error("device_pending"));
    if (auto unloaded = transport.unload(); !unloaded)
        return core::unexpected(std::move(unloaded.error()));
    return {};
}
auto isDeviceRequest(AudioWorkerCommandKind kind) noexcept -> bool {
    switch (kind) {
    case AudioWorkerCommandKind::openDevice:
    case AudioWorkerCommandKind::replaceDevice:
    case AudioWorkerCommandKind::recycleDevice:
    case AudioWorkerCommandKind::ordinaryOperation:
        return true;
    default:
        return false;
    }
}
} // namespace
struct AudioWorker::State final {
    State(AudioWorkerOptions o, DeviceFactory f, DecodeClip d)
        : options(o), factory(std::move(f)), decode(std::move(d)),
          channel(o.capacity, o.controlReserve, internal::pd::memory::domainCommandAudio) {}
    AudioWorkerOptions options;
    DeviceFactory factory;
    DecodeClip decode;
    OwnerChannel<AudioWorkerCommand, AudioWorkerReply> channel;
    std::atomic<bool> shutdown{}, exited{};
    std::atomic<bool> deviceRequestInFlight{};
    std::atomic<std::uint64_t> deviceRequestId{};
    std::atomic<AudioPublication::Fault> fault{AudioPublication::Fault::none};
    std::thread thread;
    mutable std::mutex publicationMutex;
    AudioPublication publication;
};
AudioWorker::AudioWorker(std::unique_ptr<State> state) : state_(std::move(state)) {}
auto AudioWorker::start(AudioWorkerOptions options, DeviceFactory factory, DecodeClip decode)
    -> core::Result<std::unique_ptr<AudioWorker>> try {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    const bool needsExecutionScope = options.openDeviceOnStart;
#else
    const bool needsExecutionScope = false;
#endif
    const bool ordinaryProduction = options.ordinaryPlayback && !options.openDeviceOnStart &&
                                    !options.testOnly && !options.beforeExitForTest &&
                                    !options.beforeDispatchForTest;
    const bool candidateOrTestAdmission = !options.ordinaryPlayback && options.testOnly &&
                                          (!needsExecutionScope || options.sessionScope != 0) &&
                                          static_cast<bool>(decode);
    if ((!ordinaryProduction && !candidateOrTestAdmission) || !options.timeDomain || !factory ||
        !options.capacity || options.controlReserve >= options.capacity ||
        options.serviceInterval.count() < 1)
        return core::unexpected(error("profile_incomplete"));
    auto worker = std::unique_ptr<AudioWorker>{
        new AudioWorker{std::make_unique<State>(options, std::move(factory), std::move(decode))}};
    auto* state = worker->state_.get();
    state->thread = std::thread{[state] { run(*state); }};
    return worker;
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}
AudioWorker::~AudioWorker() {
    requestShutdown();
    if (state_->thread.joinable())
        state_->thread.join();
}
auto AudioWorker::post(AudioWorkerCommand command, bool control) -> core::Result<std::uint64_t> {
    if (state_->shutdown.load(std::memory_order_acquire) || exited())
        return core::unexpected(error("owner_closed"));
    const bool deviceRequest = isDeviceRequest(command.kind);
    if (deviceRequest && state_->deviceRequestInFlight.exchange(true, std::memory_order_acq_rel))
        return core::unexpected(error("control_pending"));
    auto posted = state_->channel.post(std::move(command), control);
    if (!posted) {
        if (deviceRequest) {
            state_->deviceRequestId.store(0, std::memory_order_release);
            state_->deviceRequestInFlight.store(false, std::memory_order_release);
        }
        return posted;
    }
    if (deviceRequest)
        state_->deviceRequestId.store(*posted, std::memory_order_release);
    return posted;
}
auto AudioWorker::poll(std::uint64_t id)
    -> core::Result<std::optional<core::Result<AudioWorkerReply>>> {
    return state_->channel.poll(id);
}
auto AudioWorker::acknowledge(std::uint64_t id) -> core::Result<void> {
    auto acknowledged = state_->channel.ack(id);
    if (!acknowledged)
        return acknowledged;
    if (state_->deviceRequestInFlight.load(std::memory_order_acquire) &&
        state_->deviceRequestId.load(std::memory_order_acquire) == id) {
        state_->deviceRequestId.store(0, std::memory_order_release);
        state_->deviceRequestInFlight.store(false, std::memory_order_release);
    }
    return acknowledged;
}
void AudioWorker::waitFor(std::chrono::milliseconds duration) {
    state_->channel.waitFor(duration);
}
void AudioWorker::waitForReply(std::uint64_t id, std::chrono::steady_clock::duration duration) {
    state_->channel.waitForReply(id, duration);
}
auto AudioWorker::publication() const -> core::Result<AudioPublication> try {
    std::lock_guard lock{state_->publicationMutex};
    auto result = state_->publication;
    result.fault = state_->fault.load(std::memory_order_acquire);
    return result;
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}
void AudioWorker::requestShutdown() {
    state_->channel.closeAdmission();
    state_->shutdown.store(true, std::memory_order_release);
    state_->channel.wake();
}
auto AudioWorker::exited() const noexcept -> bool {
    return state_->exited.load(std::memory_order_acquire);
}
auto AudioWorker::admissionClosed() const -> bool {
    return state_->channel.admissionClosed();
}
auto AudioWorker::joinExited() -> core::Result<void> try {
    if (!exited())
        return core::unexpected(error("control_pending"));
    if (state_->thread.joinable())
        state_->thread.join();
    return {};
} catch (...) {
    return core::unexpected(error("control_pending"));
}
void AudioWorker::run(State& state) noexcept {
    const internal::pd::memory::ExecutionTagScope memoryScope{
        internal::pd::memory::ownerAudioWorker, internal::pd::memory::domainAudio};
    OwnedAudioDevice* clockDevice{};
    const auto publish = [&](audio::IAudioTransport* transport,
                             std::optional<core::Error> failure = {}) {
        AudioPublication next;
        if (transport) {
            next.clock = transport->snapshot();
            next.metrics = transport->metrics();
            next.settings = transport->effectiveSettings();
        }
        next.timeDomain = state.options.timeDomain;
        next.sampleMonotonicUs = nowUs();
        if (transport && clockDevice) {
            if (auto sample = clockDevice->clockObservation()) {
                next.clock = sample->clock;
                next.sampleReady = sample->sampleMonotonicUs.has_value();
                next.sampleMonotonicUs = sample->sampleMonotonicUs.value_or(next.sampleMonotonicUs);
                next.maximumPresentedFrame = sample->maximumPresentedFrame;
                next.errorBoundUs = sample->errorBoundUs;
            }
        }
        next.serviceError = std::move(failure);
        next.fault = state.fault.load(std::memory_order_acquire);
        std::lock_guard lock{state.publicationMutex};
        if (state.publication.sequence == UINT64_MAX)
            throw std::overflow_error{"Audio publication sequence exhausted"};
        next.sequence = state.publication.sequence + 1;
        state.publication = std::move(next);
    };
    try {
        // All dependencies are constructed and destructed here, including the transport/store.
        audio::AudioClipStore store{state.options.clipLimits};
        std::unique_ptr<OwnedAudioDevice> device;
        bool deviceUsable = true;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        std::optional<AudioOwner> owner;
#endif
        bool started = false;
        if (state.options.openDeviceOnStart) {
            auto opened = state.factory(store);
            if (!opened || !*opened) {
                state.fault.store(AudioPublication::Fault::device, std::memory_order_release);
                publish(nullptr, opened ? error("profile_incomplete") : opened.error());
            } else {
                device = std::move(*opened);
                clockDevice = device.get();
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                auto createdOwner = AudioOwner::create(
                    state.options.sessionScope, device->transport(),
                    [&device] { return device->isolateCallbacks(); }, state.options.capacity,
                    state.options.controlReserve);
                if (!createdOwner) {
                    state.fault.store(AudioPublication::Fault::allocation,
                                      std::memory_order_release);
                    publish(&device->transport(), createdOwner.error());
                } else {
                    owner.emplace(std::move(*createdOwner));
                    started = true;
                }
#else
                started = true;
#endif
            }
        } else {
            started = true;
        }
        if (started) {
            struct Clip final {
                std::uint64_t candidate{};
                audio::AudioClipHandle handle;
                std::vector<std::byte> encoded;
            };
            std::vector<Clip> clips;
            clips.reserve(state.options.clipLimits.maxClips);
            auto nextService = std::chrono::steady_clock::now();
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            // Device replacement cannot move the raw transport under a live execution AudioOwner.
            const bool lifecycleAllowed = !owner.has_value();
#else
            const bool lifecycleAllowed = true;
#endif
            while (!state.shutdown.load(std::memory_order_acquire)) {
                if (auto job = state.channel.take()) {
                    const auto execute = [&]() -> core::Result<AudioWorkerReply> {
                        const auto& command = job->second;
                        // Ordinary Player workers share this owner but only admit device lifecycle
                        // and facade operations; candidate commands must never dispatch through it.
                        if (state.options.ordinaryPlayback) {
                            switch (command.kind) {
                            case AudioWorkerCommandKind::openDevice:
                            case AudioWorkerCommandKind::replaceDevice:
                            case AudioWorkerCommandKind::recycleDevice:
                            case AudioWorkerCommandKind::ordinaryOperation:
                                break;
                            default:
                                return core::unexpected(error("context_stale"));
                            }
                        }
                        if (command.kind == AudioWorkerCommandKind::ordinaryOperation) {
                            if (!state.options.ordinaryPlayback || !device || !deviceUsable ||
                                !command.ordinaryOperation)
                                return core::unexpected(error("context_stale"));
                            core::Result<void> outcome =
                                core::unexpected(error("capacity_exceeded"));
                            try {
                                outcome = command.ordinaryOperation(*device, store);
                            } catch (...) {
                                outcome = core::unexpected(error("capacity_exceeded"));
                            }
                            // Publish the post-operation observation before the terminal reply.
                            // This callback is facade work; the worker adds no implicit service
                            // call.
                            publish(&device->transport());
                            if (!outcome)
                                return core::unexpected(outcome.error());
                            return AudioWorkerReply{};
                        }
                        if (command.kind == AudioWorkerCommandKind::decode) {
                            if (!command.candidateId)
                                return core::unexpected(error("context_stale"));
                            for (const auto& clip : clips)
                                if (clip.candidate == command.candidateId) {
                                    if (clip.encoded != command.encoded)
                                        return core::unexpected(error("message_conflict"));
                                    AudioWorkerReply reply;
                                    reply.clip.emplace(clip.handle);
                                    return reply;
                                }
                            if (clips.size() == state.options.clipLimits.maxClips)
                                return core::unexpected(error("capacity_exceeded"));
                            // Reserve owning decode identity before publishing a store handle.
                            auto encoded = command.encoded;
                            auto decoded = state.decode(encoded);
                            if (!decoded)
                                return core::unexpected(decoded.error());
                            auto handle = store.registerClip(std::move(*decoded));
                            if (!handle)
                                return core::unexpected(handle.error());
                            clips.push_back({command.candidateId, *handle, std::move(encoded)});
                            AudioWorkerReply reply;
                            reply.clip.emplace(*handle);
                            return reply;
                        }
                        if (command.kind == AudioWorkerCommandKind::openDevice) {
                            if (!lifecycleAllowed)
                                return core::unexpected(error("context_stale"));
                            if (device)
                                return core::unexpected(error("message_conflict"));
                            auto opened = state.factory(store);
                            if (!opened || !*opened) {
                                deviceUsable = false;
                                state.fault.store(AudioPublication::Fault::device,
                                                  std::memory_order_release);
                                auto failure =
                                    opened ? error("profile_incomplete") : opened.error();
                                publish(nullptr, failure);
                                return core::unexpected(std::move(failure));
                            }
                            device = std::move(*opened);
                            clockDevice = device.get();
                            deviceUsable = true;
                            state.fault.store(AudioPublication::Fault::none,
                                              std::memory_order_release);
                            publish(&device->transport());
                            return AudioWorkerReply{};
                        }
                        if (command.kind == AudioWorkerCommandKind::replaceDevice) {
                            if (!lifecycleAllowed)
                                return core::unexpected(error("context_stale"));
                            if (!device)
                                return core::unexpected(error("context_stale"));
                            if (auto retired = retireDevice(*device); !retired) {
                                auto failure = retired.error();
                                deviceUsable = false;
                                clockDevice = nullptr;
                                state.fault.store(AudioPublication::Fault::device,
                                                  std::memory_order_release);
                                publish(nullptr, failure);
                                return core::unexpected(std::move(failure));
                            }
                            clockDevice = nullptr;
                            device.reset();
                            deviceUsable = false;
                            auto opened = state.factory(store);
                            if (!opened || !*opened) {
                                auto failure =
                                    opened ? error("profile_incomplete") : opened.error();
                                state.fault.store(AudioPublication::Fault::device,
                                                  std::memory_order_release);
                                publish(nullptr, failure);
                                return core::unexpected(std::move(failure));
                            }
                            device = std::move(*opened);
                            clockDevice = device.get();
                            deviceUsable = true;
                            state.fault.store(AudioPublication::Fault::none,
                                              std::memory_order_release);
                            publish(&device->transport());
                            return AudioWorkerReply{};
                        }
                        if (command.kind == AudioWorkerCommandKind::recycleDevice) {
                            if (!lifecycleAllowed)
                                return core::unexpected(error("context_stale"));
                            if (!device)
                                return core::unexpected(error("context_stale"));
                            if (auto retired = retireDevice(*device); !retired) {
                                auto failure = retired.error();
                                deviceUsable = false;
                                clockDevice = nullptr;
                                state.fault.store(AudioPublication::Fault::device,
                                                  std::memory_order_release);
                                publish(nullptr, failure);
                                return core::unexpected(std::move(failure));
                            }
                            clockDevice = nullptr;
                            device.reset();
                            deviceUsable = true;
                            publish(nullptr);
                            return AudioWorkerReply{};
                        }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                        if (!owner)
                            return core::unexpected(error("context_stale"));
                        core::Result<StepReceipt> receipt =
                            core::unexpected(error("context_stale"));
                        switch (command.kind) {
                        case AudioWorkerCommandKind::prepareActive:
                            receipt = owner->prepareActive(command.step);
                            break;
                        case AudioWorkerCommandKind::prepare: {
                            if (!command.step.target.audioClip)
                                return core::unexpected(error("context_stale"));
                            auto lease = store.lease(*command.step.target.audioClip);
                            if (!lease)
                                return core::unexpected(lease.error());
                            receipt = owner->prepare(command.step, std::move(*lease));
                            break;
                        }
                        case AudioWorkerCommandKind::fence:
                            receipt = owner->pause(command.step);
                            break;
                        case AudioWorkerCommandKind::activate:
                            receipt = owner->activate(command.step);
                            break;
                        case AudioWorkerCommandKind::activateSilent:
                            receipt = owner->activateSilent(command.step);
                            break;
                        case AudioWorkerCommandKind::stop:
                            receipt = owner->stop(command.step);
                            break;
                        case AudioWorkerCommandKind::isolate:
                            receipt = owner->isolate(command.step);
                            break;
                        case AudioWorkerCommandKind::retire:
                            receipt = owner->retire(command.step);
                            break;
                        case AudioWorkerCommandKind::close:
                            receipt = owner->close(command.step);
                            break;
                        case AudioWorkerCommandKind::cancel:
                            receipt = owner->cancel(command.step);
                            break;
                        case AudioWorkerCommandKind::query:
                            receipt = owner->steps().query(command.queryKey);
                            break;
                        default:
                            break;
                        }
                        if (!receipt)
                            return core::unexpected(receipt.error());
                        const bool transportChanged =
                            command.kind == AudioWorkerCommandKind::activate ||
                            command.kind == AudioWorkerCommandKind::activateSilent ||
                            command.kind == AudioWorkerCommandKind::fence ||
                            command.kind == AudioWorkerCommandKind::stop ||
                            command.kind == AudioWorkerCommandKind::retire;
                        if (device && transportChanged && receipt->status == StepStatus::applied) {
                            std::optional<core::Error> priorServiceError;
                            {
                                std::lock_guard lock{state.publicationMutex};
                                priorServiceError = state.publication.serviceError;
                            }
                            // Publish the actual post-command transport snapshot before the
                            // terminal reply so callers cannot observe the previous state.
                            // Preserve any pending service error; this is not a service poll.
                            publish(&device->transport(), std::move(priorServiceError));
                        }
                        if (command.kind == AudioWorkerCommandKind::retire &&
                            receipt->status == StepStatus::applied &&
                            receipt->effects.referencesReleased) {
                            for (auto it = clips.begin(); it != clips.end();) {
                                if (!command.step.target.candidateId ||
                                    command.step.target.candidateId == it->candidate) {
                                    auto removed = store.remove(it->handle);
                                    if (!removed)
                                        return core::unexpected(removed.error());
                                    it = clips.erase(it);
                                } else
                                    ++it;
                            }
                        }
                        AudioWorkerReply reply;
                        reply.step.emplace(std::move(*receipt));
                        return reply;
#else
                        return core::unexpected(error("context_stale"));
#endif
                    };
                    try {
                        if (state.options.beforeDispatchForTest)
                            state.options.beforeDispatchForTest(job->first, job->second);
                        state.channel.complete(job->first, execute());
                    } catch (...) {
                        state.channel.complete(job->first,
                                               core::unexpected(error("capacity_exceeded")));
                    }
                }
                const auto now = std::chrono::steady_clock::now();
                if (now >= nextService) {
                    if (!state.options.ordinaryPlayback && device && deviceUsable) {
                        auto& transport = device->transport();
                        auto valid = device->recheckDevice();
                        auto serviced = transport.service();
                        std::optional<core::Error> failure;
                        if (!valid)
                            failure = valid.error();
                        else if (!serviced)
                            failure = serviced.error();
                        if (failure)
                            state.fault.store(valid ? AudioPublication::Fault::service
                                                    : AudioPublication::Fault::device,
                                              std::memory_order_release);
                        publish(&transport, std::move(failure));
                    }
                    nextService = now + state.options.serviceInterval;
                }
                state.channel.waitFor(state.options.serviceInterval);
            }
            if (device) {
                // Shutdown never waits for a main-thread GPU action. Destruction remains local.
                auto& transport = device->transport();
                auto stopped = transport.snapshot().source.state == audio::PlaybackState::Empty
                                   ? core::Result<void>{}
                                   : transport.stop();
                auto isolated = device->isolateCallbacks();
                auto unloaded = isolated && *isolated
                                    ? transport.unload()
                                    : core::Result<void>{core::unexpected(error("device_pending"))};
                std::optional<core::Error> failure;
                if (!stopped)
                    failure = stopped.error();
                else if (!isolated)
                    failure = isolated.error();
                else if (!*isolated)
                    failure = error("device_pending");
                else if (!unloaded)
                    failure = unloaded.error();
                if (failure)
                    state.fault.store(AudioPublication::Fault::device, std::memory_order_release);
                publish(&transport, std::move(failure));
            }
        }
    } catch (...) {
        state.fault.store(AudioPublication::Fault::allocation, std::memory_order_release);
        try {
            publish(nullptr, error("capacity_exceeded"));
        } catch (...) {
        }
    }
    state.channel.closeAdmission();
    while (auto pending = state.channel.take())
        state.channel.complete(pending->first, core::unexpected(error("owner_closed")));
    if (state.options.beforeExitForTest) {
        try {
            state.options.beforeExitForTest();
        } catch (...) {
            state.fault.store(AudioPublication::Fault::allocation, std::memory_order_release);
        }
    }
    state.exited.store(true, std::memory_order_release);
}
} // namespace cuexis::playback::detail
