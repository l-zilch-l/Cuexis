class GraphSink final : public json::ISaxEventSink {
    using Kind = json::SaxEventKind;
    using Event = json::SaxEvent;
    enum class Node {
        Root,
        Static,
        Timing,
        Camera,
        Transform,
        Identity,
        Entity,
        Component,
        Feature,
        Tempo,
        Stop,
        ResourceUse,
        PathStep,
        Definitions,
        Coordination,
        Row,
        Reference,
        Features,
        Tempos,
        Stops,
        Entities,
        Components,
        Resources,
        Path,
        Vector,
        Rational,
        Rows
    };
    enum class Table {
        Global,
        Requirement,
        Pattern,
        Measure,
        Domain,
        Merged,
        Resource,
        Relation,
        Solver,
        Binding,
        Claim
    };
    struct IdentityValue {
        std::uint32_t kind{};
        chart::ExplicitEntityIdentity explicitValue;
        chart::GeneratedEntityIdentity generatedValue;
    };
    struct ComponentValue {
        std::uint32_t kind{};
        chart::CanonicalTransform transform;
        chart::CanonicalRenderable renderable;
        chart::CanonicalCamera camera;
    };
    struct Numbers {
        std::array<double, 4> values{};
        std::array<std::int64_t, 2> integers{};
    };
    using Data =
        std::variant<std::monostate, chart::CameraData, chart::CanonicalTransform, IdentityValue,
                     chart::CanonicalEntity, ComponentValue, chart::CanonicalFeature,
                     chart::TempoEvent, chart::TimingStop, chart::CanonicalResourceUse,
                     chart::SemanticIdentityStep, Numbers, Ref>;
    struct Frame {
        Node node;
        Table table{Table::Global};
        std::uint64_t seen{};
        std::size_t count{};
        std::string key{};
        Data data{};
    };

  public:
    GraphSink(GraphWireRows& model, GraphReaderLimits limits, chart::PackedChartLimits physical)
        : model_(model), limits_(limits), physical_(physical) {}
    auto onEvent(const Event& event) -> core::Result<void> override;
    auto identity() const -> const std::string& {
        return identity_;
    }
    bool complete() const {
        return complete_ && frames_.empty();
    }

  private:
    static auto names(Node node) -> std::string_view;
    static auto fieldIndex(Node node, std::string_view key) -> unsigned;
    static auto required(Node node) -> std::uint64_t;
    static auto unsignedInteger(const Event& e, std::uint64_t maximum = UINT64_MAX)
        -> std::uint64_t;
    static auto signedInteger(const Event& e) -> std::int64_t;
    static auto text(const Event& e) -> std::string;
    static auto number(const Event& e) -> double;
    static auto f32(double value) -> float;
    template <typename T> static auto data(Frame& frame) -> T&;
    void addStringBytes(std::size_t size);
    void atom(GraphAtom value);
    void key(const Event& e);
    void push(Node node, Table table = Table::Global);
    static auto table(std::string_view key) -> Table;
    void start(bool object);
    void scalar(const Event& e);
    void finishRow(Table selected);
    void end();
    void consume(const Event& event);
    GraphWireRows& model_;
    GraphReaderLimits limits_;
    chart::PackedChartLimits physical_;
    std::vector<Frame> frames_;
    std::vector<GraphAtom> atoms_;
    std::size_t rowStringBytes_{};
    std::string identity_;
    bool started_{}, complete_{};
};
