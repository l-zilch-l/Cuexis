auto inspect5(std::span<const std::byte> bytes, PackedChartLimits limits, bool gameplay)
    -> core::Result<PackedChartStatistics> {
    const auto budget = limits_detail::effectiveLimits(limits);
    if (bytes.size() < 96)
        return core::unexpected(
            fail("packed.header.invalid_size", "Packed chart is smaller than the fixed header"));
    if (bytes.size() > budget.maxPackedFileBytes)
        return core::unexpected(
            fail("packed.budget.file_bytes", "Packed chart exceeds the file byte budget"));
    ByteReader reader(bytes);
    auto magic = reader.readBytes(8);
    if (!magic || std::memcmp(magic->data(), "CXPK5\0\0\0", 8) != 0)
        return core::unexpected(
            fail("packed.header.invalid_magic", "Packed chart magic is invalid"));
    auto version = reader.readU16();
    auto header = reader.readU16();
    auto flags = reader.readU32();
    auto total = reader.readU32();
    auto dirOff = reader.readU32();
    auto count = reader.readU32();
    auto dirBytes = reader.readU32();
    if (!version || !header || !flags || !total || !dirOff || !count || !dirBytes)
        return core::unexpected(fail("packed.header.truncated", "Packed header is truncated"));
    // Spec 3.2 and 5.1: the directory size is a checked uint64 product before any reservation and
    // before the directory is read, so a wrapped count cannot size an allocation.
    const auto directoryBytesExpected = static_cast<std::uint64_t>(*count) * 32U;
    if (*version != 1 || *header != 96 || *flags != 1 || *dirOff != 96 || *total != bytes.size() ||
        directoryBytesExpected > std::numeric_limits<std::uint32_t>::max() ||
        *dirBytes != static_cast<std::uint32_t>(directoryBytesExpected) ||
        static_cast<std::uint64_t>(*dirOff) + *dirBytes > bytes.size())
        return core::unexpected(fail("packed.header.invalid", "Packed header fields are invalid"));
    auto semanticHash = reader.readBytes(32);
    if (!semanticHash)
        return core::unexpected(std::move(semanticHash.error()));
    auto entities = reader.readU32();
    auto requirements = reader.readU32();
    auto events = reader.readU32();
    auto decoded = reader.readU32();
    auto strings = reader.readU32();
    auto refs = reader.readU32();
    auto revision = reader.readU32();
    auto headerCrc = reader.readU32();
    if (!entities || !requirements || !events || !decoded || !strings || !refs || !revision ||
        !headerCrc)
        return core::unexpected(
            fail("packed.header.truncated", "Packed header counters are truncated"));
    if (*headerCrc != crc32(bytes.first(92)))
        return core::unexpected(fail("packed.header.crc", "Packed header CRC mismatch"));
    // Spec 5.1: only the implemented candidate revision may be read, and the Foundation profile
    // declares no schedule events. Neither declaration may be ignored as "nothing to do".
    if (gameplay ? (*revision != 5U) : (*revision != 1U))
        return core::unexpected(
            fail("packed.header.unsupported_revision", "Packed candidate revision is unsupported"));
    if (*events != 0U)
        return core::unexpected(
            fail("packed.header.events", "Foundation revision 1 declares no schedule events"));
    // Spec 3.2: the declared counters are pre-checked per field, so a rejection names the budget
    // that was exceeded instead of a single aggregate counter diagnostic. The counters are only
    // a pre-check; decode() re-counts the actual tables and compares them below.
    if (*entities > budget.maxPackedEntities)
        return core::unexpected(
            fail("packed.budget.entities", "Packed chart exceeds the entity budget"));
    if (*requirements > budget.maxPackedRequirements)
        return core::unexpected(
            fail("packed.budget.requirements", "Packed chart exceeds the requirement budget"));
    if (*strings > budget.maxPackedStrings)
        return core::unexpected(
            fail("packed.budget.strings", "Packed chart exceeds the string budget"));
    if (*refs > budget.maxPackedReferences)
        return core::unexpected(
            fail("packed.budget.references", "Packed chart exceeds the typed reference budget"));
    if (*decoded > budget.maxPackedDecodedBytes)
        return core::unexpected(
            fail("packed.budget.decoded_bytes", "Packed chart exceeds the decoded byte budget"));
    PackedChartStatistics stats{bytes.size(), *decoded, *strings, *refs, *entities, *requirements};
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    ranges.reserve(*count);
    std::set<std::string> sectionNames;
    std::uint64_t decodedSum = 0;
    for (std::uint32_t i = 0; i < *count; ++i) {
        auto code = reader.readBytes(4);
        auto codec = reader.readU8();
        auto fl = reader.readU8();
        auto res = reader.readU16();
        auto off = reader.readU32();
        auto enc = reader.readU32();
        auto dec = reader.readU32();
        auto rec = reader.readU32();
        auto crc = reader.readU32();
        auto res2 = reader.readU32();
        if (!code || !codec || !fl || !res || !off || !enc || !dec || !rec || !crc || !res2)
            return core::unexpected(
                fail("packed.directory.invalid", "Packed directory entry is truncated"));
        std::string name(reinterpret_cast<const char*>(code->data()), 4);
        if (*codec != 0 || *res != 0 || *res2 != 0 || *enc != *dec || *off > bytes.size() ||
            *enc > bytes.size() - *off)
            return core::unexpected(
                fail("packed.directory.invalid", "Packed directory entry is invalid"));
        if (!sectionNames.insert(name).second)
            return core::unexpected(
                fail("packed.directory.duplicate", "Packed section is duplicated"));
        if (auto role = classify5(name, *fl, gameplay); !role)
            return core::unexpected(std::move(role.error()));
        // Spec 3.3: the per-section ceiling applies to every directory entry, including the
        // optional inspection sections whose payload a reader still has to read and CRC-check.
        // It precedes the section CRC so an over-budget section is refused before its payload is
        // touched.
        if (*dec > budget.maxPackedSectionBytes)
            return core::unexpected(
                fail("packed.budget.section_bytes", "Packed section exceeds the section budget"));
        if (crc32(bytes.subspan(*off, *enc)) != *crc)
            return core::unexpected(fail("packed.section.crc", "Packed section CRC mismatch"));
        ranges.emplace_back(*off, *enc);
        decodedSum += *dec;
    }
    std::sort(ranges.begin(), ranges.end());
    std::uint64_t expectedOffset = 96U + static_cast<std::uint64_t>(*dirBytes);
    for (const auto& range : ranges) {
        if (range.first != expectedOffset)
            return core::unexpected(
                fail("packed.directory.layout", "Packed section ranges overlap or contain gaps"));
        expectedOffset += range.second;
    }
    if (expectedOffset != bytes.size() || decodedSum != *decoded)
        return core::unexpected(
            fail("packed.directory.size", "Packed decoded byte count is inconsistent"));
    return stats;
}

auto header5(Decoder& d) -> core::Result<void> {
    auto bytes = d.bytes;
    bool gameplay = d.gameplay;
    ByteReader header(bytes);
    (void)header.readBytes(8);
    (void)header.readU16();
    (void)header.readU16();
    (void)header.readU32();
    (void)header.readU32();
    (void)header.readU32();
    auto directoryCount = header.readU32();
    auto directoryBytes = header.readU32();
    if (!directoryCount || !directoryBytes)
        return core::unexpected(
            fail("packed.directory.truncated", "Packed directory is truncated"));
    auto semanticHashField = header.readBytes(32);
    if (!semanticHashField)
        return core::unexpected(std::move(semanticHashField.error()));
    auto entityCountField = header.readU32();
    auto requirementCountField = header.readU32();
    auto eventCount = header.readU32();
    auto decodedBytes = header.readU32();
    auto stringCountField = header.readU32();
    auto refCountField = header.readU32();
    auto revisionField = header.readU32();
    auto headerCrc = header.readU32();
    if (!entityCountField || !requirementCountField || !eventCount || !decodedBytes ||
        !stringCountField || !refCountField || !revisionField || !headerCrc ||
        (gameplay ? (*revisionField != 5U) : (*revisionField != 1U)))
        return core::unexpected(
            fail("packed.header.invalid", "Packed header counters are invalid"));
    d.directories.reserve(*directoryCount);
    std::set<std::string> seen;
    for (std::uint32_t index = 0; index < *directoryCount; ++index) {
        auto codeBytes = header.readBytes(4);
        auto codec = header.readU8();
        auto flags = header.readU8();
        auto reserved = header.readU16();
        auto offset = header.readU32();
        auto encoded = header.readU32();
        auto decoded = header.readU32();
        auto records = header.readU32();
        auto sectionCrc = header.readU32();
        auto reserved2 = header.readU32();
        if (!codeBytes || !codec || !flags || !reserved || !offset || !encoded || !decoded ||
            !records || !sectionCrc || !reserved2)
            return core::unexpected(
                fail("packed.directory.truncated", "Packed directory is truncated"));
        std::string code(reinterpret_cast<const char*>(codeBytes->data()), 4);
        if (!seen.insert(code).second)
            return core::unexpected(
                fail("packed.directory.duplicate", "Packed section is duplicated"));
        if (*codec != 0 || *reserved != 0 || *reserved2 != 0 || *encoded != *decoded ||
            *offset > bytes.size() || *encoded > bytes.size() - *offset)
            return core::unexpected(
                fail("packed.directory.invalid", "Packed directory entry is invalid"));
        // Spec 5.3: the same registry decision as inspect(). Foundation semantic sections are
        // parsed, the registered inspection section and unknown inspection sections are ignored,
        // and later-contract sections are refused.
        auto role = classify5(code, *flags, gameplay);
        if (!role)
            return core::unexpected(std::move(role.error()));
        auto data = bytes.subspan(*offset, *encoded);
        if (crc32(data) != *sectionCrc)
            return core::unexpected(fail("packed.section.crc", "Packed section CRC mismatch"));
        d.directories.push_back(Directory{std::move(code), data, *records, *role});
    }
    for (const auto required :
         {"META", "TIME", "STR0", "REF0", "IDN0", "ARCH", "ENT0", "CNS0", "REQ0"})
        if (!d.section(required))
            return core::unexpected(
                fail("packed.directory.required", "Packed required section is missing"));
    if (gameplay) {
        for (const auto required :
             {"GPH0", "GPR0", "GPD0", "GRC0", "ANI1", "BHV1", "SCN1", "TIM1", "RES1", "JPR1"}) {
            if (!d.section(required)) {
                return core::unexpected(
                    fail("packed.directory.required", "Gameplay required section is missing"));
            }
        }
        if (d.section("STR0")->records != *stringCountField ||
            d.section("REF0")->records != *refCountField ||
            d.section("ENT0")->records != *entityCountField ||
            d.section("IDN0")->records != *entityCountField || d.section("META")->records != 1U ||
            d.section("TIME")->records != 1U || d.section("GPH0")->records != 1U ||
            d.section("GPR0")->records != *requirementCountField ||
            d.section("REQ0")->records != 0U || d.section("CNS0")->records != 0U ||
            d.section("REQ0")->data.size() != 2U || !d.section("CNS0")->data.empty()) {
            return core::unexpected(
                fail("packed.header.invalid", "Revision-2 section counters are inconsistent"));
        }
    }

    d.semanticHash = *semanticHashField;
    d.entityCount = *entityCountField;
    d.requirementCount = *requirementCountField;
    d.stringCount = *stringCountField;
    d.refCount = *refCountField;
    d.revision = *revisionField;
    return {};
}
auto run5(Decoder& decoder) -> core::Result<CanonicalSemanticChart> {
    if (auto step = header5(decoder); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readStrings(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readRefs(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readMeta(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readTiming(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readIdentity(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readArchetypes(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readEntities(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.applyStreams("TRN0", 0); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.applyStreams("REN0", 1); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.applyStreams("CAM0", 2); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readConstraints(); !step)
        return core::unexpected(std::move(step.error()));
    if (auto step = decoder.readRequirements(); !step)
        return core::unexpected(std::move(step.error()));
    return decoder.finish();
}
