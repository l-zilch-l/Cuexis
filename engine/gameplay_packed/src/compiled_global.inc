template <typename A, typename M> void compiledGlobal(A& a, M& m) {
    auto& g = m.graph;
    a.fields(g.gameplayVersion, g.graphRevision, g.rulesetRef);
    require(g.gameplayVersion == 3 && g.graphRevision == 3, "GPH0.gameplayVersion",
            "unsupported gameplay version");
    projected(a, 13, 8, {g.rulesetRef});
    a.value(m.profiles.normalizationProfileToken);
    projected(a, 13, 4, {m.profiles.normalizationProfileToken});
    a.value(m.profiles.coordinatorPolicyToken);
    projected(a, 13, 6, {m.profiles.coordinatorPolicyToken});
    if constexpr (A::reading) {
        a.value(m.resolver);
    } else if (a.mode != Mode::hash) {
        a.value(m.resolver);
    }
    a.value(m.close);
    // Projection precedes the timebase it identifies; decode defers the equality check until the ID
    // exists.
    if constexpr (A::reading) {
        std::string key;
        a.ref(13, key);
        timebase(a, m.timebase, m.profileId, m.unit);
        require(key == projection(2, {m.profileId}), "GPH0.timebaseProjection",
                "wrong timebase projection");
    } else {
        projected(a, 13, 2, {m.profileId});
        timebase(a, m.timebase, m.profileId, m.unit);
    }
    projected(a, 13, 3, {m.profileId});
    late(a, m.latePolicy);
    a.fields(g.declaredFeatures.features, g.declaredCapabilities.capabilities,
             g.closureContributions.features, g.closureContributions.capabilities,
             g.derivedFeatures.features, g.derivedCapabilities.capabilities,
             g.resourceClosure.resources);
    if constexpr (A::reading) {
        a.fields(g.sourceClosure.sourceDocumentIds, g.sourceClosure.compilerProfileToken);
        for (auto& n : std::span{m.counts}.first(10)) {
            a.value(n);
        }
    } else if (a.mode != Mode::hash) {
        a.fields(g.sourceClosure.sourceDocumentIds, g.sourceClosure.compilerProfileToken);
        for (auto& n : std::span{m.counts}.first(10)) {
            a.value(n);
        }
    }
    if (executionRevision(m.candidateRevision)) {
        a.value(g.executionProfile);
    }
}
