// Compile each reference with the positive consumer's real include surface. The volatile
// pointer is used by main, so an optimizer cannot discard its link-time relocation.
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <map>

#if defined(PROBE_SOURCE)
namespace cuexis::gameplay_packed {
struct CompiledSourceContext;
auto compilePreparedArtifact(std::string_view, const CompiledSourceContext&, CompiledArtifactLimits)
    -> core::Result<CompiledCapsule>;
} // namespace cuexis::gameplay_packed
auto* volatile symbol = &cuexis::gameplay_packed::compilePreparedArtifact;
#elif defined(PROBE_WRITER)
namespace cuexis::gameplay_packed {
auto encodeCompiledCapsule(const CompiledCapsule&, CompiledArtifactLimits)
    -> core::Result<std::vector<std::byte>>;
}
auto* volatile symbol = &cuexis::gameplay_packed::encodeCompiledCapsule;
#elif defined(PROBE_GRAPH_WRITER)
namespace cuexis::gameplay_packed {
auto encodeCompiledGraph(const CompiledCapsule&, GraphWriterLimits, CompiledArtifactLimits)
    -> core::Result<std::string>;
} // namespace cuexis::gameplay_packed
auto* volatile symbol = &cuexis::gameplay_packed::encodeCompiledGraph;
#elif defined(PROBE_LEGACY)
namespace cuexis::gameplay_packed {
struct EncodeRequest;
auto encode(const EncodeRequest&, chart::PackedChartLimits) -> core::Result<std::vector<std::byte>>;
} // namespace cuexis::gameplay_packed
auto* volatile symbol = &cuexis::gameplay_packed::encode;
#elif defined(PROBE_LEGACY_DECODE)
namespace cuexis::gameplay_packed {
struct DecodeContext;
struct PreparedCapsule;
auto decode(std::span<const std::byte>, const DecodeContext&, chart::PackedChartLimits)
    -> core::Result<PreparedCapsule>;
} // namespace cuexis::gameplay_packed
auto* volatile symbol = &cuexis::gameplay_packed::decode;
#elif defined(PROBE_LEGACY_GRAPH)
namespace cuexis::gameplay_packed {
struct DecodeContext;
struct PreparedCapsule;
auto decodeGraph(std::string_view, const DecodeContext&, GraphReaderLimits,
                 chart::PackedChartLimits) -> core::Result<PreparedCapsule>;
} // namespace cuexis::gameplay_packed
auto* volatile symbol = &cuexis::gameplay_packed::decodeGraph;
#elif defined(PROBE_ASSEMBLE)
namespace cuexis::judgement {
struct AssemblyRequest;
struct AssembledGameplay;
auto assembleGameplay(const AssemblyRequest&) -> core::Result<AssembledGameplay>;
} // namespace cuexis::judgement
auto* volatile symbol = &cuexis::judgement::assembleGameplay;
#elif defined(PROBE_REASSEMBLE)
namespace cuexis::judgement {
struct ResolvedGameplayPrepareRequest;
class PreparedGameplay;
auto prepareResolvedGameplay(const ResolvedGameplayPrepareRequest&)
    -> core::Result<PreparedGameplay>;
} // namespace cuexis::judgement
auto* volatile symbol = &cuexis::judgement::prepareResolvedGameplay;
#elif defined(PROBE_PROJECTION)
namespace cuexis::playback {
struct GameplayFactBinding;
namespace detail {
struct PreparedProjection;
class PresentationProjectionAdapter {
  public:
    static auto prepare(std::span<const GameplayFactBinding>,
                        std::map<std::string, std::size_t, std::less<>>)
        -> core::Result<PreparedProjection>;
};
} // namespace detail
} // namespace cuexis::playback
auto* volatile symbol = &cuexis::playback::detail::PresentationProjectionAdapter::prepare;
#endif
int main() {
    return symbol == nullptr;
}
