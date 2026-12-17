#include "frame_observation.hpp"
#include <algorithm>
#include <atomic>
#include <cuexis_internal/allocation_observer.hpp>
#include <cuexis_internal/presentation_metrics.hpp>

namespace cuexis::playback::detail {
namespace {
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
std::atomic<FaultSlot::Stage> injectedAllocationFault{FaultSlot::Stage::none};
std::atomic<FaultSlot::Stage> injectedCapacityFault{FaultSlot::Stage::none};
std::atomic<std::uint64_t> injectedFaultAttempts{};
#endif
auto error(std::string_view code) -> core::Error {
    return {"host.rpa." + std::string{code}, "Frame observation protocol rejected"};
}
// Fixed, zero-allocation delivery for an actual allocation failure. The stage is read back from
// the delivered Error and matches the value reported to the reserved fault slot.
auto allocationFailure(core::ErrorStage stage) noexcept -> core::Error {
    return core::Error::interned(core::intern("host.rpa.allocation_failed"),
                                 core::intern("Frame observation operation could not allocate"),
                                 stage);
}
auto capacityError() -> core::Error {
    return core::Error::interned(
        core::intern("host.rpa.capacity_exceeded"),
        core::intern("Frame observation configured capacity cannot hold the fixed journal"),
        FaultSlot::Stage::configure);
}
auto idBytes(const FeedbackId& id) noexcept -> std::size_t {
    return sizeof(FeedbackId) + id.targetId.capacity() + id.bindingId.capacity() + 2;
}
auto feedbackBytes(const FeedbackObservation& f) noexcept -> std::size_t {
    return sizeof(FeedbackObservation) + idBytes(f.id);
}
auto receiptBytes(const PresentReceipt& r) noexcept -> std::size_t {
    std::size_t bytes = 0, depth = 0;
    for (auto* e = r.cause ? &*r.cause : nullptr; e; e = e->cause()) {
        if (++depth > 16)
            return SIZE_MAX;
        const auto add = [&](std::size_t n) {
            if (n > 4096 || bytes > 8192 - n)
                return false;
            bytes += n;
            return true;
        };
        if (!add(sizeof(core::Error) + 64) ||
            !add(e->context().capacity() * sizeof(core::ErrorContext)) ||
            !add(e->code().size() + 32) || !add(e->message().size() + 32))
            return SIZE_MAX;
        for (const auto& c : e->context())
            if (!add(c.key.capacity() + 1) || !add(c.value.capacity() + 1))
                return SIZE_MAX;
    }
    return bytes;
}
} // namespace
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
void armFrameObservationAllocationFault(FaultSlot::Stage stage) noexcept {
    injectedAllocationFault.store(stage, std::memory_order_relaxed);
}
void armFrameObservationCapacityFault(FaultSlot::Stage stage) noexcept {
    injectedCapacityFault.store(stage, std::memory_order_relaxed);
}
auto takeFrameObservationInjectedFault(FaultSlot::Stage stage) noexcept -> bool {
    const auto allocation = injectedAllocationFault.load(std::memory_order_relaxed);
    if (allocation != FaultSlot::Stage::none && allocation == stage) {
        injectedAllocationFault.store(FaultSlot::Stage::none, std::memory_order_relaxed);
        injectedFaultAttempts.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    const auto capacity = injectedCapacityFault.load(std::memory_order_relaxed);
    if (capacity != FaultSlot::Stage::none && capacity == stage) {
        injectedCapacityFault.store(FaultSlot::Stage::none, std::memory_order_relaxed);
        injectedFaultAttempts.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    return false;
}
auto frameObservationInjectedFaultAttempts() noexcept -> std::uint64_t {
    return injectedFaultAttempts.load(std::memory_order_relaxed);
}
#endif
auto copyPresentReceipt(const PresentReceipt& input) -> core::Result<PresentReceipt> try {
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::copyReceipt)) {
        throw std::bad_alloc{};
    }
#endif
    std::array<const core::Error*, 16> chain{};
    std::size_t count = 0, bytes = 0;
    for (auto* e = input.cause ? &*input.cause : nullptr; e; e = e->cause()) {
        if (count == chain.size() || e->context().size() > 64)
            return core::unexpected(error("context_stale"));
        const auto add = [&](std::size_t n) {
            if (n > 4096 || bytes > 4096 - n)
                return false;
            bytes += n;
            return true;
        };
        if (!add(e->code().size()) || !add(e->message().size()))
            return core::unexpected(error("context_stale"));
        for (const auto& c : e->context())
            if (!add(sizeof(core::ErrorContext)) || !add(c.key.size()) || !add(c.value.size()))
                return core::unexpected(error("context_stale"));
        chain[count++] = e;
    }
    std::optional<core::Error> cause;
    while (count) {
        const auto& e = *chain[--count];
        core::Error copy{std::string{e.code()}, std::string{e.message()}};
        for (const auto& c : e.context())
            copy.withContext(std::string{c.key.data(), c.key.size()},
                             std::string{c.value.data(), c.value.size()});
        if (cause)
            copy.withCause(std::move(*cause));
        cause = std::move(copy);
    }
    auto result = input;
    result.cause = std::move(cause);
    return result;
} catch (...) {
    return core::unexpected(allocationFailure(FaultSlot::Stage::copyReceipt));
}
auto rematerializeRetainedSnapshot(const FrameSnapshot& retained, FrameViewport viewport)
    -> core::Result<FrameSnapshot> try {
    if (!viewport.width || !viewport.height)
        return core::unexpected(core::Error{"playback.viewport.invalid",
                                            "FrameViewport width and height must be positive"});
    FrameSnapshot result = retained;
    result.viewportWidth = viewport.width;
    result.viewportHeight = viewport.height;
    if (result.camera.active) {
        const auto projection =
            core::makePerspective(result.camera.fovY * 3.14159265358979323846 / 180.0,
                                  static_cast<double>(viewport.width) / viewport.height,
                                  result.camera.nearPlane, result.camera.farPlane);
        if (!projection)
            return core::unexpected(core::Error{"playback.snapshot.camera_invalid",
                                                "Active camera parameters are invalid"}
                                        .withCause(projection.error()));
        std::copy(projection->values.begin(), projection->values.end(),
                  result.camera.projectionMatrix);
    }
    return result;
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}

FrameObservationLedger::FrameObservationLedger(
    HostContext c, std::uint64_t scope, std::vector<std::optional<FrameRecord>> frames,
    std::vector<std::optional<FeedbackObservation>> feedback)
    : context_(c), scope_(scope), frames_(std::move(frames)), feedback_(std::move(feedback)) {}
auto FrameObservationLedger::configure(Limits limits) -> core::Result<void> try {
    if (!owner_.isCurrent() || !limits.bytes || !limits.tombstones || !limits.coverageIntervals ||
        !limits.members || limits.retentionUs <= 0 || limits.receiptDeadlineUs <= 0 || lastFrame_)
        return core::unexpected(error("profile_incomplete"));
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::configure)) {
        throw std::bad_alloc{};
    }
#endif
    std::vector<std::optional<FeedbackObservation>>(limits.tombstones).swap(tombstones_);
    feedbackTimes_.resize(feedback_.size());
    tombstoneTimes_.resize(limits.tombstones);
    std::vector<Coverage> coverage;
    coverage.reserve(limits.coverageIntervals);
    coverage_.swap(coverage);
    limits_ = limits;
    journalBytes_ =
        frames_.capacity() * sizeof(frames_[0]) + feedback_.capacity() * sizeof(feedback_[0]) +
        tombstones_.capacity() * sizeof(tombstones_[0]) +
        (feedbackTimes_.capacity() + tombstoneTimes_.capacity()) * sizeof(std::int64_t) +
        coverage_.capacity() * sizeof(Coverage);
    if (journalBytes_ > limits.bytes) {
        // A measured, configured budget that cannot hold the fixed journal is real capacity
        // exhaustion, not a missing profile and not an allocation failure.
        reportCapacityFailure(FaultSlot::Stage::configure);
        return core::unexpected(capacityError());
    }
    peakJournalBytes_ = journalBytes_;
    return {};
} catch (...) {
    reportAllocationFailure(FaultSlot::Stage::configure);
    return core::unexpected(allocationFailure(FaultSlot::Stage::configure));
}
void FrameObservationLedger::rememberLoss(std::uint64_t first, std::uint64_t last) noexcept {
    historyLost_ = true;
    if (!first || last < first)
        return;

    const auto touches = [](const Coverage& interval, std::uint64_t rangeFirst,
                            std::uint64_t rangeLast) noexcept {
        return (interval.last == UINT64_MAX || interval.last + 1 >= rangeFirst) &&
               (rangeLast == UINT64_MAX || interval.first <= rangeLast + 1);
    };

    // Keep intervals sorted, disjoint and non-adjacent so an out-of-order loss can extend left,
    // bridge several intervals, or sit before the current tail without swallowing a gap.
    std::size_t begin = 0;
    while (begin < coverage_.size() && coverage_[begin].last != UINT64_MAX &&
           coverage_[begin].last + 1 < first)
        ++begin;

    std::size_t end = begin;
    auto mergedFirst = first;
    auto mergedLast = last;
    while (end < coverage_.size() && touches(coverage_[end], mergedFirst, mergedLast)) {
        mergedFirst = std::min(mergedFirst, coverage_[end].first);
        mergedLast = std::max(mergedLast, coverage_[end].last);
        ++end;
    }

    if (end > begin) {
        if (end > begin + 1) {
            const auto removed = end - begin - 1;
            for (std::size_t i = end; i < coverage_.size(); ++i)
                coverage_[i - removed] = coverage_[i];
            coverage_.resize(coverage_.size() - removed);
        }
        coverage_[begin] = {mergedFirst, mergedLast};
        return;
    }

    if (coverage_.size() < limits_.coverageIntervals) {
        // The vector was reserved to the configured bound, so this insertion never exceeds it.
        coverage_.emplace_back();
        for (std::size_t i = coverage_.size() - 1; i > begin; --i)
            coverage_[i] = coverage_[i - 1];
        coverage_[begin] = {first, last};
        return;
    }

    // At the fixed capacity, a new disjoint interval keeps the existing conservative policy:
    // collapse all recorded bounds and holes into one incomplete interval.
    coverage_.front().first = std::min(first, coverage_.front().first);
    coverage_.front().last = std::max(last, coverage_.back().last);
    coverage_.resize(1);
}
void FrameObservationLedger::dropAttempt(std::size_t index) noexcept {
    auto& slot = frames_[index];
    if (!slot)
        return;
    attemptsEvicted_ = true;
    rememberLoss(slot->frameId, slot->frameId);
    // The evicted attempt is one individually identified missing record.
    recordKnownLoss();
    if ((slot->submitted ||
         (slot->dispatch && slot->dispatch->state.load() != DispatchState::notSubmitted)) &&
        (!slot->receipt || slot->receipt->status == PresentStatus::unknown)) {
        bool unknownEvidence = false;
        for (const auto& id : slot->membership)
            for (auto& f : feedback_)
                if (f && f->id == id && f->status == FeedbackStatus::created) {
                    f->status = FeedbackStatus::unknownEvidence;
                    unknownEvidence = true;
                }
        // The known loss is counted, but a visible feedback observation left without present
        // evidence is incomplete: the report must not claim an exact count for that state.
        if (unknownEvidence)
            recordMissing();
    }
    journalBytes_ -= slot->bytes;
    slot.reset();
}
void FrameObservationLedger::dropFeedback(std::size_t index) noexcept {
    auto& slot = feedback_[index];
    if (!slot)
        return;
    feedbackEvicted_ = true;
    // The record moves into a still-queryable tombstone, so it is not missing yet. It is counted
    // once only when the tombstone is overwritten here, trimmed, or expires in maintain().
    if (slot->id.projectionScope == scope_)
        feedbackLossCommitThrough_ = std::max(feedbackLossCommitThrough_, slot->id.commitId);
    if (slot->id.projectionScope == scope_)
        feedbackLossThrough_ = std::max(feedbackLossThrough_.value_or(INT64_MIN), slot->created);
    if (slot->status == FeedbackStatus::created)
        slot->status = FeedbackStatus::unknownEvidence;
    auto& old = tombstones_[tombstoneNext_];
    if (old) {
        // The overwritten tombstone can no longer be queried; count that missing record once.
        recordKnownLoss();
        journalBytes_ -= feedbackBytes(*old);
    }
    old = std::move(slot);
    tombstoneTimes_[tombstoneNext_] = feedbackTimes_[index];
    slot.reset();
    tombstoneNext_ = (tombstoneNext_ + 1) % tombstones_.size();
}
void FrameObservationLedger::trim(std::size_t needed) noexcept {
    for (std::size_t n = 0;
         journalBytes_ > limits_.bytes - std::min(needed, limits_.bytes) && n < frames_.size(); ++n)
        dropAttempt((nextFrame_ + n) % frames_.size());
    for (std::size_t n = 0;
         journalBytes_ > limits_.bytes - std::min(needed, limits_.bytes) && n < tombstones_.size();
         ++n) {
        auto& old = tombstones_[(tombstoneNext_ + n) % tombstones_.size()];
        if (old) {
            journalBytes_ -= feedbackBytes(*old);
            old.reset();
            // A trimmed tombstone is one identified historical observation record lost.
            recordKnownLoss();
        }
    }
}
void FrameObservationLedger::maintain(std::int64_t now) noexcept {
    if (!owner_.isCurrent())
        return;
    now_ = std::max(now_, now);
    const auto elapsed = [&](std::int64_t at, std::int64_t duration) {
        return now_ >= at && static_cast<std::uint64_t>(now_) - static_cast<std::uint64_t>(at) >=
                                 static_cast<std::uint64_t>(duration);
    };
    for (std::size_t i = 0; i < frames_.size(); ++i)
        if (auto& f = frames_[i]; f) {
            if (elapsed(f->insertedAt, limits_.retentionUs)) {
                dropAttempt(i);
                continue;
            }
            if (elapsed(f->insertedAt, limits_.receiptDeadlineUs) && !f->receipt &&
                (f->submitted ||
                 (f->dispatch && f->dispatch->state.load() == DispatchState::transferred))) {
                // Preserve the unknown receipt so an eventual success is only late evidence. The
                // frame record still exists, so this is unknown evidence, not a missing record.
                f->receipt = PresentReceipt{
                    f->context, f->frameId, f->projectionScope, PresentStatus::unknown, 0, {}};
                for (const auto& id : f->membership)
                    for (auto& b : feedback_)
                        if (b && b->id == id && b->status == FeedbackStatus::created)
                            b->status = FeedbackStatus::unknownEvidence;
                recordMissing();
            }
        }
    for (std::size_t i = 0; i < feedback_.size(); ++i)
        if (feedback_[i] && elapsed(feedbackTimes_[i], limits_.retentionUs))
            dropFeedback(i);
    for (std::size_t i = 0; i < tombstones_.size(); ++i)
        if (tombstones_[i] && elapsed(tombstoneTimes_[i], limits_.retentionUs)) {
            journalBytes_ -= feedbackBytes(*tombstones_[i]);
            tombstones_[i].reset();
            // An expired tombstone is one identified historical observation record lost.
            recordKnownLoss();
        }
}
auto FrameObservationLedger::coverage() const noexcept -> CoverageView {
    std::uint64_t first = UINT64_MAX, last = 0;
    for (const auto& f : frames_)
        if (f) {
            first = std::min(first, f->frameId);
            last = std::max(last, f->frameId);
        }
    // Exact only if every lost record was counted individually and the count did not saturate. A
    // non-zero unknown marker keeps the report conservative; it is never added to lossEvents.
    const bool exact = unknownCount_ == 0 && knownLosses_ != UINT64_MAX;
    return {coverage_,        last ? first : 0, last,         knownLosses_,  exact,
            attemptsEvicted_, feedbackEvicted_, receiptLoss_, historyMisses_};
}
void FrameObservationLedger::recordMissing() noexcept {
    historyLost_ = true;
    if (unknownCount_ != UINT64_MAX)
        ++unknownCount_;
}
void FrameObservationLedger::recordKnownLoss() noexcept {
    // Saturation is reported by exactLossCount=false; the count itself never wraps.
    if (knownLosses_ != UINT64_MAX)
        ++knownLosses_;
}
void FrameObservationLedger::coverageLost() noexcept {
    recordMissing();
    // At least one record or operation outcome was lost; the cardinality beyond it is unknown.
    recordKnownLoss();
    for (auto& f : feedback_)
        if (f && f->status == FeedbackStatus::created)
            f->status = FeedbackStatus::unknownEvidence;
}
void FrameObservationLedger::coverageLostForRange(std::uint64_t first,
                                                  std::uint64_t last) noexcept {
    coverageLost();
    if (first && first <= last)
        rememberLoss(first, last);
}
void FrameObservationLedger::receiptLost(std::uint64_t sessionFirst, std::uint64_t sessionLast,
                                         std::uint64_t scopeFirst, std::uint64_t scopeLast,
                                         std::uint64_t frameFirst,
                                         std::uint64_t frameLast) noexcept {
    receiptLoss_ = true;
    recordMissing();
    // Receipt ranges are merged before they reach the ledger, so at least one receipt was lost but
    // the exact number inside the ranges is not countable.
    recordKnownLoss();
    for (const auto& f : frames_)
        if (f && f->context.sessionScope >= sessionFirst &&
            f->context.sessionScope <= sessionLast && f->projectionScope >= scopeFirst &&
            f->projectionScope <= scopeLast && f->frameId >= frameFirst &&
            f->frameId <= frameLast &&
            (!f->receipt || f->receipt->status == PresentStatus::unknown)) {
            for (const auto& id : f->membership)
                for (auto* table : {&feedback_, &tombstones_})
                    for (auto& b : *table)
                        if (b && b->id == id && b->status == FeedbackStatus::created)
                            b->status = FeedbackStatus::unknownEvidence;
        }
}
auto FrameObservationLedger::retainedAttempts() const noexcept -> std::size_t {
    return std::count_if(frames_.begin(), frames_.end(), [](const auto& f) { return bool(f); });
}
auto FrameObservationLedger::create(HostContext c, std::uint64_t scope, std::size_t fc,
                                    std::size_t bc) -> core::Result<FrameObservationLedger> try {
    const internal::pd::memory::ExecutionTagScope memoryScope{
        internal::pd::memory::ownerPlaybackWorker, internal::pd::memory::domainJournal};
    if (!c.sessionScope || !scope || !fc || !bc || fc > SIZE_MAX - bc)
        return core::unexpected(error("profile_incomplete"));
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::create)) {
        throw std::bad_alloc{};
    }
#endif
    FrameObservationLedger result{c, scope, std::vector<std::optional<FrameRecord>>(fc),
                                  std::vector<std::optional<FeedbackObservation>>(bc)};
    auto configured = result.configure(Limits{});
    if (!configured)
        return core::unexpected(configured.error());
    return result;
} catch (...) {
    return core::unexpected(allocationFailure(FaultSlot::Stage::create));
}
auto FrameObservationLedger::feedback(FeedbackId id, std::int64_t created,
                                      std::optional<GameplayPresentationTick> expiry)
    -> core::Result<void> try {
    if (!owner_.isCurrent() || id.projectionScope != scope_ || (expiry && expiry->value <= created))
        return core::unexpected(error("context_stale"));
    for (const auto& f : feedback_)
        if (f && f->id == id) {
            if (f->created != created ||
                (bool(f->expiry) != bool(expiry) || (expiry && f->expiry->value != expiry->value)))
                return core::unexpected(error("message_conflict"));
            return {};
        }
    for (const auto& old : tombstones_)
        if (old && old->id == id) {
            if (old->created != created || (bool(old->expiry) != bool(expiry) ||
                                            (expiry && old->expiry->value != expiry->value)))
                return core::unexpected(error("message_conflict"));
            return {};
        }
    if (id.targetId.size() > 256 || id.bindingId.size() > 256) {
        coverageLost();
        return {};
    }
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::feedback)) {
        throw std::bad_alloc{};
    }
#endif
    const auto initial = feedbackLossThrough_ && created <= *feedbackLossThrough_ &&
                                 id.commitId <= feedbackLossCommitThrough_
                             ? FeedbackStatus::unknownEvidence
                             : FeedbackStatus::created;
    FeedbackObservation incoming{std::move(id), created, expiry, initial, false};
    const auto bytes = feedbackBytes(incoming);
    dropFeedback(nextFeedback_);
    trim(bytes);
    if (bytes > limits_.bytes || journalBytes_ > limits_.bytes - bytes) {
        feedbackLossThrough_ = std::max(feedbackLossThrough_.value_or(INT64_MIN), created);
        feedbackLossCommitThrough_ = std::max(feedbackLossCommitThrough_, incoming.id.commitId);
        coverageLost();
        return {};
    }
    auto& slot = feedback_[nextFeedback_];
    slot.emplace(std::move(incoming));
    journalBytes_ += bytes;
    peakJournalBytes_ = std::max(peakJournalBytes_, journalBytes_);
    feedbackTimes_[nextFeedback_] = now_;
    nextFeedback_ = (nextFeedback_ + 1) % feedback_.size();
    return {};
} catch (...) {
    coverageLost();
    return {};
}
auto FrameObservationLedger::publish(FrameEnvelope frame) -> core::Result<void> {
    return publishImpl(std::move(frame), false);
}
auto FrameObservationLedger::publishRetained(FrameEnvelope frame,
                                             const RetainedPresentation& retained)
    -> core::Result<void> {
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
    const auto& original = retained.frame();
    if (!original || original->projectionScope != scope_ ||
        original->context.sessionScope != context_.sessionScope ||
        original->context.contentIdentity != context_.contentIdentity ||
        original->context.resourceGeneration != context_.resourceGeneration ||
        original->context.rendererGeneration != context_.rendererGeneration ||
        frame.presentationTick != original->presentationTick ||
        frame.membershipView() != original->membershipView())
        return core::unexpected(error("context_stale"));
    return publishImpl(std::move(frame), true);
}
auto FrameObservationLedger::publishImpl(FrameEnvelope frame, bool retained)
    -> core::Result<void> try {
    internal::pd::Timer measurement{internal::pd::Stage::ledgerPublish};
    if (!owner_.isCurrent() || frame.context != context_ || frame.projectionScope != scope_ ||
        !frame.frameId || frame.frameId <= lastFrame_ ||
        (!retained && lastTick_ && frame.presentationTick && *frame.presentationTick < *lastTick_))
        return core::unexpected(error("context_stale"));
    for (const auto& id : frame.membershipView()) {
        auto f = query(id);
        if (id.projectionScope != scope_ || !frame.presentationTick ||
            (f && (*frame.presentationTick < f->created ||
                   (f->expiry && *frame.presentationTick >= f->expiry->value))) ||
            (!f && !historyLost_))
            return core::unexpected(error("context_stale"));
    }
    const auto frameId = frame.frameId;
    bool frameLossRecorded = false;
    try {
        if (latest_) {
            // This owning response has never been transferred: dropping it is not an unknown call.
            latestFrame_.reset();
            latest_.reset();
        }
        lastFrame_ = frameId;
        if (!retained && frame.presentationTick)
            lastTick_ = frame.presentationTick;
        const auto& members = frame.membershipView();
        if (members.size() > limits_.members) {
            coverageLostForRange(frameId, frameId);
            return {};
        }
        std::size_t bytes = sizeof(FrameRecord);
        for (const auto& id : members) {
            if (id.targetId.size() > 256 || id.bindingId.size() > 256) {
                coverageLostForRange(frameId, frameId);
                return {};
            }
            bytes += sizeof(FeedbackId) + id.targetId.size() + id.bindingId.size() + 64;
        }
        dropAttempt(nextFrame_);
        trim(bytes);
        if (bytes > limits_.bytes || journalBytes_ > limits_.bytes - bytes) {
            coverageLostForRange(frameId, frameId);
            return {};
        }
        auto& slot = frames_[nextFrame_];
        try {
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
            if (takeFrameObservationInjectedFault(FaultSlot::Stage::publish)) {
                throw std::bad_alloc{};
            }
#endif
            slot.emplace(FrameRecord{frame.context,
                                     frameId,
                                     frame.projectionScope,
                                     members,
                                     {},
                                     false,
                                     frame.dispatch,
                                     frame.consumerId,
                                     frame.requestId,
                                     frame.source ? frame.source->resultVersion : 0,
                                     frame.presentationTick,
                                     0,
                                     now_,
                                     bytes});
            journalBytes_ += bytes;
            peakJournalBytes_ = std::max(peakJournalBytes_, journalBytes_);
            latest_ = nextFrame_;
            nextFrame_ = (nextFrame_ + 1) % frames_.size();
        } catch (...) {
            coverageLostForRange(frameId, frameId);
            frameLossRecorded = true;
            slot.reset();
        }
        latestFrame_.emplace(std::move(frame));
        return {};
    } catch (...) {
        if (!frameLossRecorded)
            coverageLostForRange(frameId, frameId);
        return {};
    }
} catch (...) {
    coverageLost();
    return {};
}
auto FrameObservationLedger::recordAttempt(const FrameEnvelope& frame) -> core::Result<void> try {
    // The compatibility publication wrapper has a single transfer slot, never journal payload
    // history. PD4 already has an owning synchronized Ready slot and only records metadata here.
    FrameEnvelope metadata;
    metadata.context = frame.context;
    metadata.frameId = frame.frameId;
    metadata.projectionScope = frame.projectionScope;
    metadata.presentationTick = frame.presentationTick;
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::recordAttempt)) {
        throw std::bad_alloc{};
    }
#endif
    metadata.membership = frame.membershipView();
    metadata.dispatch = frame.dispatch;
    metadata.consumerId = frame.consumerId;
    metadata.requestId = frame.requestId;
    metadata.source = frame.source;
    auto published = publishImpl(std::move(metadata), frame.retainedSerial != 0);
    latestFrame_.reset();
    latest_.reset();
    return published;
} catch (...) {
    // Only fill an incomplete interval when the attempt carries a reliable identity for this
    // ledger; otherwise keep the unknown-source lower bound without fabricating a range or flag.
    if (frame.frameId && frame.frameId > lastFrame_ && frame.projectionScope == scope_ &&
        frame.context == context_)
        coverageLostForRange(frame.frameId, frame.frameId);
    else
        coverageLost();
    return {};
}
auto FrameObservationLedger::takeLatest() -> core::Result<std::optional<FrameEnvelope>> {
    internal::pd::Timer measurement{internal::pd::Stage::ledgerTake};
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
    if (!latestFrame_)
        return std::optional<FrameEnvelope>{};
    if (latest_ && frames_[*latest_])
        frames_[*latest_]->submitted = true;
    latest_.reset();
    auto result = std::move(latestFrame_);
    latestFrame_.reset();
    return result;
}
auto FrameObservationLedger::observe(const PresentReceipt& r) -> core::Result<void> try {
    internal::pd::Timer measurement{internal::pd::Stage::receipt};
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::observe)) {
        throw std::bad_alloc{};
    }
#endif
    auto record = std::find_if(frames_.begin(), frames_.end(), [&](const auto& f) {
        return f && f->frameId == r.frameId && f->context == r.context &&
               f->projectionScope == r.projectionScope;
    });
    if (record == frames_.end())
        return core::unexpected(error("context_stale").withContext("history", "unavailable"));
    auto& f = **record;
    if (!f.submitted && (!f.dispatch || f.dispatch->state.load() != DispatchState::transferred))
        return core::unexpected(error("message_conflict"));
    if (f.receipt) {
        if (f.receipt->status != PresentStatus::unknown && r.status == PresentStatus::unknown)
            return {};
        if (f.receipt->status == r.status && f.receipt->callMonotonicUs == r.callMonotonicUs &&
            sameHostError(f.receipt->cause, r.cause))
            return {};
        if (f.receipt->status != PresentStatus::unknown || r.status == PresentStatus::unknown)
            return core::unexpected(error("message_conflict"));
    }
    auto recorded = copyPresentReceipt(r);
    if (!recorded) {
        receiptLost(r.context.sessionScope, r.context.sessionScope, r.projectionScope,
                    r.projectionScope, r.frameId, r.frameId);
        return {};
    }
    const auto bytes = receiptBytes(*recorded);
    const auto previous = f.receiptStorageBytes;
    const auto extra = bytes > previous ? bytes - previous : 0;
    if (bytes == SIZE_MAX || extra > limits_.bytes || journalBytes_ > limits_.bytes - extra) {
        receiptLost(r.context.sessionScope, r.context.sessionScope, r.projectionScope,
                    r.projectionScope, r.frameId, r.frameId);
        return {};
    }
    f.receipt = std::move(*recorded);
    f.receivedAt = now_;
    f.bytes = f.bytes - previous + bytes;
    journalBytes_ = journalBytes_ - previous + bytes;
    f.receiptStorageBytes = bytes;
    peakJournalBytes_ = std::max(peakJournalBytes_, journalBytes_);
    for (const auto& id : f.membership)
        for (auto* table : {&feedback_, &tombstones_})
            for (auto& observation : *table)
                if (observation && observation->id == id) {
                    if (r.status == PresentStatus::succeeded) {
                        if (observation->status == FeedbackStatus::created &&
                            id.projectionScope == scope_)
                            observation->status = FeedbackStatus::confirmedPresent;
                        else if (observation->status != FeedbackStatus::confirmedPresent)
                            observation->laterConfirmed = true;
                    } else if (r.status == PresentStatus::unknown &&
                               observation->status == FeedbackStatus::created) {
                        observation->status = FeedbackStatus::unknownEvidence;
                        if (unknownCount_ != UINT64_MAX)
                            ++unknownCount_;
                    }
                }
    return {};
} catch (...) {
    receiptLost(r.context.sessionScope, r.context.sessionScope, r.projectionScope,
                r.projectionScope, r.frameId, r.frameId);
    reportAllocationFailure(FaultSlot::Stage::observe);
    return core::unexpected(allocationFailure(FaultSlot::Stage::observe));
}
auto FrameObservationLedger::expire(std::int64_t tick) -> core::Result<void> try {
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
    for (auto& f : feedback_)
        if (f && f->id.projectionScope == scope_ && f->expiry && f->expiry->value <= tick &&
            f->status == FeedbackStatus::created) {
            bool missing = false;
            for (const auto& record : frames_)
                if (record &&
                    std::find(record->membership.begin(), record->membership.end(), f->id) !=
                        record->membership.end() &&
                    (record->submitted || (record->dispatch && record->dispatch->state.load() ==
                                                                   DispatchState::transferred)) &&
                    (!record->receipt || record->receipt->status == PresentStatus::unknown))
                    missing = true;
            f->status =
                missing ? FeedbackStatus::unknownEvidence : FeedbackStatus::expiredUnconfirmed;
            if (missing && unknownCount_ != UINT64_MAX)
                ++unknownCount_;
        }
    return {};
} catch (...) {
    coverageLost();
    reportAllocationFailure(FaultSlot::Stage::expire);
    return core::unexpected(allocationFailure(FaultSlot::Stage::expire));
}
auto FrameObservationLedger::rebind(HostContext context) -> core::Result<void> {
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
    if (context == context_)
        return {};
    auto clockOnly = context_;
    clockOnly.clockSegment = context.clockSegment;
    const bool forwardClock = context.clockSegment > context_.clockSegment && context == clockOnly;
    if (context.sessionScope != context_.sessionScope ||
        context.contentIdentity != context_.contentIdentity ||
        context.resourceGeneration != context_.resourceGeneration ||
        context.rendererGeneration != context_.rendererGeneration ||
        context.clockSegment < context_.clockSegment || context.runEpoch < context_.runEpoch ||
        (context.controlSequence <= context_.controlSequence && !forwardClock))
        return core::unexpected(error("context_stale"));
    // Old attempts remain immutable and late receipts still match their original context.
    // Dropping admission of an unclaimed old frame does not invent presentation evidence.
    latest_.reset();
    latestFrame_.reset();
    context_ = context;
    return {};
}

auto FrameObservationLedger::activate(HostContext context, std::uint64_t scope)
    -> core::Result<void> try {
    auto clockOnly = context_;
    clockOnly.clockSegment = context.clockSegment;
    const bool forwardClock = context.clockSegment > context_.clockSegment && context == clockOnly;
    if (!owner_.isCurrent() || !scope || scope == scope_ || context.sessionScope == 0 ||
        (context.controlSequence <= context_.controlSequence && !forwardClock))
        return core::unexpected(error("context_stale"));
    if (scope <= scope_)
        return core::unexpected(error("context_stale"));
    for (auto& f : feedback_)
        if (f && f->id.projectionScope == scope_ && f->status == FeedbackStatus::created)
            f->status = FeedbackStatus::canceledByControl;
    latest_.reset();
    latestFrame_.reset();
    context_ = context;
    scope_ = scope;
    feedbackLossThrough_.reset();
    feedbackLossCommitThrough_ = 0;
    lastTick_.reset();
    return {};
} catch (...) {
    coverageLost();
    reportAllocationFailure(FaultSlot::Stage::activate);
    return core::unexpected(allocationFailure(FaultSlot::Stage::activate));
}
auto FrameObservationLedger::query(const FeedbackId& id) const
    -> core::Result<FeedbackObservation> try {
    if (!owner_.isCurrent())
        return core::unexpected(error("owner_mismatch"));
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
    if (takeFrameObservationInjectedFault(FaultSlot::Stage::query)) {
        throw std::bad_alloc{};
    }
#endif
    for (const auto& f : feedback_)
        if (f && f->id == id)
            return *f;
    for (const auto& f : tombstones_)
        if (f && f->id == id)
            return *f;
    return core::unexpected(error("context_stale").withContext("history", "unavailable"));
} catch (...) {
    reportAllocationFailure(FaultSlot::Stage::query);
    return core::unexpected(allocationFailure(FaultSlot::Stage::query));
}
#if defined(CUEXIS_FRAME_OBSERVATION_FAULT_INJECTION)
auto FrameObservationLedger::allocationFailureForTest(FaultSlot::Stage stage) noexcept
    -> core::Error {
    return allocationFailure(stage);
}
#endif
} // namespace cuexis::playback::detail
