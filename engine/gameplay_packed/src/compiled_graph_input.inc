struct GraphInput final {
    static constexpr bool reading = true;
    static constexpr bool deferLinks = true;
    std::span<const judgement::GraphAtom> atoms;
    std::size_t position{};
    auto next() -> const judgement::GraphAtom& {
        if (position == atoms.size())
            graphInvalid("Graph typed row is truncated");
        return atoms[position++];
    }
    void value(std::uint64_t& v) {
        const auto& atom = next();
        if (const auto* n = std::get_if<std::uint64_t>(&atom))
            v = *n;
        else if (const auto* signedNumber = std::get_if<std::int64_t>(&atom);
                 signedNumber && *signedNumber >= 0)
            v = static_cast<std::uint64_t>(*signedNumber);
        else
            fail("graph.integer.out_of_range", "Expected unsigned integer Graph atom");
    }
    void value(std::uint32_t& v) {
        std::uint64_t n{};
        value(n);
        if (n > UINT32_MAX)
            fail("graph.integer.out_of_range", "Graph integer is outside u32");
        v = static_cast<std::uint32_t>(n);
    }
    void value(std::int64_t& v) {
        const auto& atom = next();
        if (const auto* n = std::get_if<std::int64_t>(&atom))
            v = *n;
        else if (const auto* unsignedNumber = std::get_if<std::uint64_t>(&atom);
                 unsignedNumber && *unsignedNumber <= INT64_MAX)
            v = static_cast<std::int64_t>(*unsignedNumber);
        else
            fail("graph.integer.out_of_range", "Graph integer is outside i64");
    }
    auto tag() -> std::uint8_t {
        std::uint32_t n{};
        value(n);
        if (n > UINT8_MAX)
            fail("graph.integer.out_of_range", "Graph tag is outside u8");
        return static_cast<std::uint8_t>(n);
    }
    void value(bool& v) {
        const auto* b = std::get_if<bool>(&next());
        if (!b)
            graphInvalid("Expected boolean Graph atom");
        v = *b;
    }
    void value(std::string& v) {
        const auto* s = std::get_if<std::string>(&next());
        if (!s)
            graphInvalid("Expected string Graph atom");
        v = *s;
    }
    void ref(std::uint8_t kind, std::string& v) {
        const auto* r = std::get_if<judgement::GraphReference>(&next());
        if (!r || r->kind != kind)
            graphInvalid("Graph reference kind does not match consuming field");
        v = r->token;
    }
    auto count() -> std::size_t {
        std::uint32_t n{};
        value(n);
        if (n > atoms.size() - position)
            graphInvalid("Graph count exceeds remaining typed row atoms");
        return n;
    }
    template <typename... T> void fields(T&... v) {
        (value(v), ...);
    }
    template <typename T> void value(std::vector<T>& v) {
        const auto n = count();
        v.clear();
        v.reserve(n);
        for (std::size_t i = 0; i < n; ++i) {
            T row{};
            value(row);
            v.push_back(std::move(row));
        }
    }
    template <typename T> void value(std::optional<T>& v) {
        bool present{};
        value(present);
        if (present) {
            T row{};
            value(row);
            v = std::move(row);
        } else {
            v.reset();
        }
    }
    template <typename T> void value(T& v) {
        visit(*this, v);
    }
};
