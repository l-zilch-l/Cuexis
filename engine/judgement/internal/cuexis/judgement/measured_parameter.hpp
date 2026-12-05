#pragma once

#include <optional>

namespace cuexis::judgement {

//  A typed late-policy parameter (Spec 3.7.4 items 1 and 2).
//
//  "Not measured" is a first-class state of the parameter, not a numeric default. The wrapper has
//  no implicit conversion to the value type, no zero default and no sentinel number, so a consumer
//  cannot accidentally read a placeholder as a measurement: it has to ask the tag first. This is
//  how the ruling's `pending_measurement` registration is represented without becoming a constant.
template <typename Value> class MeasuredParameter final {
  public:
    //  The only way to build an unmeasured parameter: the state is named at the call site.
    [[nodiscard]] static constexpr auto pendingMeasurement() noexcept -> MeasuredParameter {
        return MeasuredParameter{};
    }

    [[nodiscard]] static constexpr auto measured(Value value) noexcept -> MeasuredParameter {
        MeasuredParameter parameter;
        parameter.value_ = value;
        return parameter;
    }

    [[nodiscard]] constexpr auto isPendingMeasurement() const noexcept -> bool {
        return !value_.has_value();
    }
    [[nodiscard]] constexpr auto isMeasured() const noexcept -> bool {
        return value_.has_value();
    }

    //  Returns nullopt while the parameter is pending measurement. There is deliberately no
    //  "value or default" accessor.
    [[nodiscard]] constexpr auto measuredValue() const noexcept -> const Value* {
        return value_.has_value() ? &value_.value() : nullptr;
    }

    friend constexpr auto operator==(MeasuredParameter left, MeasuredParameter right) noexcept
        -> bool = default;

  private:
    std::optional<Value> value_{};
};

} // namespace cuexis::judgement
