#pragma once

//  Internal canonical-ingress producer. This is the non-installed bridge between the existing
//  CanonicalInput carrier and the runtime kernel's single sequence allocator. The producer fills
//  each input's actual sequence only after the kernel has atomically committed the whole batch;
//  failures leave both the input batch and the kernel cursor unchanged.

#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/recovery.hpp>

#include <vector>

namespace cuexis::judgement {

class JudgementSession;

namespace detail {

[[nodiscard]] auto receiveCanonicalBatch(JudgementSession& session,
                                         std::vector<CanonicalInput>& batch)
    -> core::Result<std::vector<runtime::IngressReceipt>>;

} // namespace detail
} // namespace cuexis::judgement
