// Included after the Capsule decoder helpers. Each SAX frame owns only its typed record.
using GraphAtom = judgement::GraphAtom;
[[noreturn]] void graphInvalid(std::string_view message) {
    fail("graph.structure.invalid", message);
}
auto graphFailure(core::Error error, std::string_view code) -> core::Error {
    core::Error result{std::string{code}, std::string{error.message()}};
    for (const auto& context : error.context())
        result.withContext(context.key, context.value);
    result.withContext("sourceCode", std::string{error.code()});
    return result;
}
template <typename F> auto graphClosure(F operation) -> decltype(operation()) {
    try {
        return operation();
    } catch (Failure& error) {
        if (error.error.code().starts_with("packed.") || error.error.code().starts_with("chart."))
            throw Failure{graphFailure(std::move(error.error), "graph.closure.invalid")};
        throw;
    }
}
