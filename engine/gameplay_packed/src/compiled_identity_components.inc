void writePreparedPrefix(IdentityByteWriter& writer,
                         const PreparedIdentityDeclarations& declarations) {
    writer.beginComponent("engine");
    writer.writeText(declarations.engine.judgementSemanticRevision);
    writer.writeText(declarations.engine.factSemanticRevision);
    writer.writeText(declarations.engine.fixedPointTableId);
    writer.writeText(declarations.engine.coordinationPhaseOrderToken);
    if (declarations.engine.executionProfileToken || declarations.engine.lateAlgorithmToken) {
        writer.writeText("execution.engine.v1");
        writer.writeBool(declarations.engine.executionProfileToken.has_value());
        if (declarations.engine.executionProfileToken) {
            writer.writeText(*declarations.engine.executionProfileToken);
        }
        writer.writeBool(declarations.engine.lateAlgorithmToken.has_value());
        if (declarations.engine.lateAlgorithmToken) {
            writer.writeText(*declarations.engine.lateAlgorithmToken);
        }
    }
    //  The snapshot state schema revision has no field here on purpose: a normalized snapshot
    //  detail must not be able to change the semantic judgement identity.
    writer.beginComponent("ruleset");
    writer.writeText(declarations.ruleset.interfaceProjectionToken);
    writer.writeCount(declarations.ruleset.moduleOrder.size());
    for (const auto& module : declarations.ruleset.moduleOrder) {
        writer.writeText(module);
    }
    writer.writeText(declarations.ruleset.buildHash);
    writer.beginComponent("chart");
}

template <typename Writer>
void writePreparedSession(Writer& writer, const PreparedIdentityDeclarations& declarations) {
    writer.beginComponent("session");
    //  The discrete-input normalization profile and the default grace source belong to the session
    //  component, where Spec 5.2 puts them.
    writer.writeText(declarations.session.loadoutToken);
    writer.writeText(declarations.session.defaultGraceSourceToken);
    writer.writeText(declarations.session.normalizationProfileToken);
    writer.writeText(declarations.session.judgementConfigToken);
}
