#include "compiled_graph_wire.hpp"
#include <algorithm>
#include <cmath>
#include <cuexis/json/parse.hpp>
#include <limits>
namespace cuexis::gameplay_packed::detail {
namespace {
using Ref = std::pair<std::uint8_t, std::string>;
struct Failure {
    core::Error error;
};
[[noreturn]] void fail(std::string_view code, std::string_view message) {
    throw Failure{core::Error{std::string(code), std::string(message)}};
}
template <class T> T checked(core::Result<T> v) {
    if (!v)
        throw Failure{std::move(v.error())};
    return std::move(*v);
}
#include "compiled_graph_errors.inc"
auto unhex(std::string_view value, std::size_t cap) -> std::vector<std::byte> {
    if (value.size() % 2)
        graphInvalid("odd Graph payload length");
    if (value.size() / 2 > cap)
        fail("capability.budget_insufficient", "Graph payload exceeds section budget");
    auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        graphInvalid("expected lowercase hex");
    };
    std::vector<std::byte> out;
    out.reserve(value.size() / 2);
    for (std::size_t i = 0; i < value.size(); i += 2)
        out.push_back(static_cast<std::byte>(nibble(value[i]) * 16 + nibble(value[i + 1])));
    return out;
}
#include "compiled_graph_sink.inc"

#include "compiled_graph_a.inc"

#include "compiled_graph_b.inc"
} // namespace
auto readGraphWire(std::string_view text, GraphReaderLimits limits,
                   chart::PackedChartLimits physical) -> core::Result<GraphWireRows> {
    try {
        if (!limits.testOnly || !limits.maxBytes || !limits.maxDepth || !limits.maxStringBytes ||
            !limits.maxValues || !limits.maxContainerElements || !limits.maxRowAtoms ||
            !limits.maxRowDecodedStringBytes)
            fail("capability.budget_insufficient",
                 "Explicit test-only Graph Reader bounds required");
        if (text.size() > limits.maxBytes)
            fail("graph.budget.exceeded", "Graph source byte limit");
        GraphWireRows result;
        GraphSink sink{result, limits, physical};
        auto parsed = json::parseEvents(text,
                                        {{limits.maxBytes, limits.maxDepth, limits.maxStringBytes},
                                         limits.maxValues,
                                         limits.maxContainerElements},
                                        sink);
        if (!parsed) {
            auto error = std::move(parsed.error());
            if (error.code() == "json.parse.duplicate_key")
                return core::unexpected(
                    graphFailure(std::move(error), "graph.structure.duplicate_key"));
            return core::unexpected(std::move(error));
        }
        if (!sink.complete())
            graphInvalid("Graph root incomplete");
        auto digest = unhex(sink.identity(), result.carrier.size());
        std::transform(digest.begin(), digest.end(), result.carrier.begin(),
                       [](auto b) { return std::to_integer<std::uint8_t>(b); });
        return result;
    } catch (Failure& failure) {
        auto error = std::move(failure.error);
        if (error.code().starts_with("packed.")) {
            auto wrapped = core::Error{"graph.structure.invalid", std::string(error.message())};
            for (const auto& c : error.context())
                wrapped.withContext(c.key, c.value);
            wrapped.withContext("sourceCode", std::string(error.code()));
            return core::unexpected(std::move(wrapped));
        }
        return core::unexpected(std::move(error));
    } catch (const std::bad_alloc&) {
        return core::unexpected(
            core::Error{"capability.budget_insufficient", "Graph wire allocation failed"});
    }
}
} // namespace cuexis::gameplay_packed::detail
