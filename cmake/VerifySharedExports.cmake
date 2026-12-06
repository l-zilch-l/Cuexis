foreach(required_variable IN ITEMS CUEXIS_SHARED_LIBRARY CUEXIS_SYMBOL_TOOL CUEXIS_SYMBOL_TOOL_KIND)
    if(NOT DEFINED ${required_variable} OR "${${required_variable}}" STREQUAL "")
        message(FATAL_ERROR "${required_variable} is required")
    endif()
endforeach()

if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    execute_process(
        COMMAND "${CUEXIS_SYMBOL_TOOL}" /nologo /exports "${CUEXIS_SHARED_LIBRARY}"
        RESULT_VARIABLE symbol_result
        OUTPUT_VARIABLE symbol_output
        ERROR_VARIABLE symbol_error)
elseif(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "objdump")
    execute_process(
        COMMAND "${CUEXIS_SYMBOL_TOOL}" -p "${CUEXIS_SHARED_LIBRARY}"
        RESULT_VARIABLE symbol_result
        OUTPUT_VARIABLE symbol_output
        ERROR_VARIABLE symbol_error)
else()
    execute_process(
        COMMAND "${CUEXIS_SYMBOL_TOOL}" -D --defined-only "${CUEXIS_SHARED_LIBRARY}"
        RESULT_VARIABLE symbol_result
        OUTPUT_VARIABLE symbol_output
        ERROR_VARIABLE symbol_error)
endif()
if(NOT symbol_result EQUAL 0)
    message(FATAL_ERROR "Shared symbol inspection failed: ${symbol_error}")
endif()

if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "objdump")
    # Required symbols must be exported, not merely present in PE import/debug tables.
    set(required_symbol_output "")
    string(REPLACE "\r\n" "\n" pe_symbol_output "${symbol_output}")
    string(REPLACE "\n" ";" pe_symbol_lines "${pe_symbol_output}")
    # Binutils prints either "[ordinal] name" or "[ordinal] +base[base] hint name".
    set(pe_export_name_pattern
        "^[ \t]*\\[[ \t]*[0-9]+\\][ \t]+(\\+base\\[[ \t]*[0-9]+\\][ \t]+[0-9A-Fa-f]+[ \t]+)?([^ \t]+)[ \t]*$")
    foreach(pe_line IN LISTS pe_symbol_lines)
        if(pe_line MATCHES "${pe_export_name_pattern}")
            string(APPEND required_symbol_output "${CMAKE_MATCH_2}\n")
        endif()
    endforeach()
elseif(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    set(required_symbol_output "${symbol_output}")
else()
    execute_process(
        COMMAND "${CUEXIS_SYMBOL_TOOL}" -D -C --defined-only "${CUEXIS_SHARED_LIBRARY}"
        RESULT_VARIABLE demangled_symbol_result
        OUTPUT_VARIABLE required_symbol_output
        ERROR_VARIABLE demangled_symbol_error)
    if(NOT demangled_symbol_result EQUAL 0)
        message(FATAL_ERROR "Shared symbol demangling failed: ${demangled_symbol_error}")
    endif()
endif()

foreach(required_symbol IN ITEMS
        PlaybackSession
        PlaybackSource
        RuntimeTimeline
        SourceCredentialAccess
        acquirePresentationResource
        computeContentRect
        computeFrameDigest
        computeFrameLayout
        extractLaidOutFrame
        fromCxcFile
        fromCxcMemory
        fromTypedProjectSource
        prepareLoad
        prepareReload
        preparedFramings
        presentationManifest
        relayoutRetainedFrame
        reload
        semanticIdentity
        validatePresentation)
    if(NOT required_symbol_output MATCHES "${required_symbol}")
        message(FATAL_ERROR "Playback shared library does not export ${required_symbol}")
    endif()
endforeach()
set(public_class_pattern "ChartClock|RealtimeClock|PlaybackSession|PlaybackSource|PreparedPlayback|RuntimeTimeline|LaidOutFrame")
set(public_mangled_classes "10ChartClock|13RealtimeClock|15PlaybackSession|14PlaybackSource|16PreparedPlayback|15RuntimeTimeline|12LaidOutFrame")
set(public_function_pattern "computeContentRect|computeFrameDigest|computeFrameLayout")
set(public_mangled_functions
    "18computeContentRect|18computeFrameDigest|18computeFrameLayout")
set(experimental_function_pattern
    "computeContentRect|computeFrameLayout|preparedFramings|extractLaidOutFrame|relayoutRetainedFrame")
set(experimental_mangled_functions
    "18computeContentRect|18computeFrameLayout|16preparedFramings|19extractLaidOutFrame|21relayoutRetainedFrame")
# T-14 build-only source reopen credential. The ordinary file Project and file CXC carriers need
# this one detail entry in every build flavor, including the default shared build, so the default
# gate allowlists the two static members by exact name and counts them below. The detail namespace
# itself stays closed, and any other member of the class remains a fatal export.
if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    set(source_credential_pattern
        "^\\?(credential|reopen)@SourceCredentialAccess@detail@playback@cuexis@@SA")
else()
    set(source_credential_pattern
        "^_ZN6cuexis8playback6detail22SourceCredentialAccess(10credential|6reopen)E")
endif()
set(source_credential_count 0)
# T-13/T-14 build-only `PlaybackSource` factories are class-level exports caused by the
# public-class dllexport annotation. They are registered here as known internal ABI, not as
# stable SDK API; the follow-up is to narrow the export to explicit members. The pattern and
# exact count keep a future extra private factory from passing silently.
if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    set(playback_source_factory_pattern
        "^\\?(createCxcFileSource|createFilesystemProjectSource)@PlaybackSource@playback@cuexis@@CA")
else()
    set(playback_source_factory_pattern
        "^_ZN6cuexis8playback14PlaybackSource(19createCxcFileSource|29createFilesystemProjectSource)E")
endif()
set(playback_source_factory_count 0)
if(CUEXIS_GAMEPLAY_CANDIDATE)
    string(APPEND public_class_pattern "|GameplayContent|GameplayResult|GameplayCheckpoint|GameplayReplay|GameplaySnapshot|GameplaySettlementBuffer")
    string(APPEND public_mangled_classes "|15GameplayContent|14GameplayResult|18GameplayCheckpoint|14GameplayReplay|16GameplaySnapshot|24GameplaySettlementBuffer")
    string(APPEND public_function_pattern "|gameplayCapabilities|encodeGameplayConfiguration|decodeGameplayConfiguration|computeGameplayReconciliationIdentity")
    string(APPEND public_mangled_functions "|20gameplayCapabilities|27encodeGameplayConfiguration|27decodeGameplayConfiguration|37computeGameplayReconciliationIdentity")
    # RR-4 experimental Playback Gameplay facade: one entry per fully qualified function name from
    # the Gameplay compatibility table. No namespace-wide allowance is granted: a name that is not
    # listed here remains outside the allowlist even when it lives in the experimental namespace.
    set(candidate_experimental_functions
        "fromCxcFileGameplayEntry|fromCxcMemoryGameplayEntry|fromFilesystemGameplayEntry|fromGameplayEntry|fromGameplayPacked|fromGameplayGraph|prepareGameplayLoad|prepareGameplayReload|prepareGameplaySettlementBuffer|submitGameplay|advanceGameplay|gameplayState|queryGameplayCapability|queryGameplay|queryGameplayPresentation|gameplayFeedback|sampleGameplayPresentation|controlGameplay|archiveGameplay|snapshotGameplay|evaluateGameplayReplay|restoreGameplay|seekGameplay|checkpointGameplay|gameplayReplayCut|computeGameplayReconciliationIdentity|invalidateGameplayClock|mapGameplayClock|beginRealtimeGameplay|beginRealtimeTail|deliverGameplayCapture|requestGameplayAdvance|queryGameplayAdvance|retireGameplayAdvance|gameplayAdvanceReceipt|acceptGameplayControl|pauseRealtimeGameplay|resumeRealtimeGameplay|gameplayExecutionLag|advanceGameplayStopCut|queryGameplayStopCut|requestGameplayAdvanceSettlement|captureGameplayDelivery|pauseRealtimeGameplaySettlement|resumeRealtimeGameplaySettlement")
    set(candidate_experimental_mangled_functions
        "24fromCxcFileGameplayEntry|26fromCxcMemoryGameplayEntry|27fromFilesystemGameplayEntry|17fromGameplayEntry|18fromGameplayPacked|17fromGameplayGraph|19prepareGameplayLoad|21prepareGameplayReload|31prepareGameplaySettlementBuffer|14submitGameplay|15advanceGameplay|13gameplayState|23queryGameplayCapability|13queryGameplay|25queryGameplayPresentation|16gameplayFeedback|26sampleGameplayPresentation|15controlGameplay|15archiveGameplay|16snapshotGameplay|22evaluateGameplayReplay|15restoreGameplay|12seekGameplay|18checkpointGameplay|17gameplayReplayCut|37computeGameplayReconciliationIdentity|23invalidateGameplayClock|16mapGameplayClock|21beginRealtimeGameplay|17beginRealtimeTail|22deliverGameplayCapture|22requestGameplayAdvance|20queryGameplayAdvance|21retireGameplayAdvance|22gameplayAdvanceReceipt|21acceptGameplayControl|21pauseRealtimeGameplay|22resumeRealtimeGameplay|20gameplayExecutionLag|22advanceGameplayStopCut|20queryGameplayStopCut|32requestGameplayAdvanceSettlement|23captureGameplayDelivery|31pauseRealtimeGameplaySettlement|32resumeRealtimeGameplaySettlement")
    # Build-only execution-host coordination entries. They are static members of one named detail
    # class, so the allowlist names both the class and every method instead of the detail namespace.
    set(candidate_detail_functions
        "enterExecutionFence|commitExecutionCandidate|releaseExecutionFence|executionFence|completeExecutionClose|validateExecutionControlBinding|validateExecutionControlProof|validateExecutionFrameContext|acceptExecutionControl|executionOwnerState|executionStepEffects|executionAdvanceRetention|retireExecutionStep|pauseExecutionStep|resumeExecutionStep|seekExecutionStep")
    set(candidate_detail_mangled_functions
        "19enterExecutionFence|24commitExecutionCandidate|21releaseExecutionFence|14executionFence|22completeExecutionClose|31validateExecutionControlBinding|29validateExecutionControlProof|29validateExecutionFrameContext|22acceptExecutionControl|19executionOwnerState|20executionStepEffects|25executionAdvanceRetention|19retireExecutionStep|18pauseExecutionStep|19resumeExecutionStep|17seekExecutionStep")
    string(APPEND experimental_function_pattern "|${candidate_experimental_functions}")
    string(APPEND experimental_mangled_functions "|${candidate_experimental_mangled_functions}")
endif()

if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    set(forbidden_symbols
        RuntimeSession
        AssetDatabase
        entt::
        cuexis::world
        computeFrameDigestVersion
        normalizePresentationFrame)
    # The detail namespace stays closed unless the candidate branch allowlists a named member.
    if(NOT CUEXIS_GAMEPLAY_CANDIDATE)
        list(APPEND forbidden_symbols "detail@playback@cuexis")
    endif()
else()
    set(forbidden_symbols
        RuntimeSession
        AssetDatabase
        4entt
        6cuexis5world
        computeFrameDigestVersion
        normalizePresentationFrame)
    if(NOT CUEXIS_GAMEPLAY_CANDIDATE)
        list(APPEND forbidden_symbols "6cuexis8playback6detail")
    endif()
endif()
if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    # The moved/exported laid-out frame ABI members are required individually; a missing export
    # annotation must fail here instead of being hidden by the class-level allowlist.
    foreach(required_symbol IN ITEMS
            "?snapshot@LaidOutFrame@experimental@playback@cuexis@@"
            "?layout@LaidOutFrame@experimental@playback@cuexis@@"
            "?source@LaidOutFrame@experimental@playback@cuexis@@"
            "?resourceToken@LaidOutFrame@experimental@playback@cuexis@@"
            "?framing@LaidOutFrame@experimental@playback@cuexis@@"
            "??0LaidOutFrame@experimental@playback@cuexis@@"
            "??1LaidOutFrame@experimental@playback@cuexis@@"
            "??4LaidOutFrame@experimental@playback@cuexis@@")
        string(FIND "${required_symbol_output}" "${required_symbol}" position)
        if(position EQUAL -1)
            message(FATAL_ERROR
                "Playback shared library does not export ${required_symbol}")
        endif()
    endforeach()
endif()

if(CUEXIS_GAMEPLAY_CANDIDATE)
    # RR-4: every gameplay facade entry from the compatibility table must be exported by the
    # experimental library. Missing one is a table omission, not an allowlist decision.
    if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
        foreach(required_name IN ITEMS
                fromCxcFileGameplayEntry fromCxcMemoryGameplayEntry
                fromFilesystemGameplayEntry fromGameplayEntry fromGameplayPacked
                fromGameplayGraph prepareGameplayLoad prepareGameplayReload
                prepareGameplaySettlementBuffer submitGameplay
                advanceGameplay gameplayState queryGameplayCapability queryGameplay
                queryGameplayPresentation gameplayFeedback sampleGameplayPresentation
                controlGameplay archiveGameplay snapshotGameplay evaluateGameplayReplay
                restoreGameplay seekGameplay checkpointGameplay gameplayReplayCut
                computeGameplayReconciliationIdentity invalidateGameplayClock mapGameplayClock
                beginRealtimeGameplay beginRealtimeTail deliverGameplayCapture
                requestGameplayAdvance queryGameplayAdvance retireGameplayAdvance
                gameplayAdvanceReceipt acceptGameplayControl pauseRealtimeGameplay
                resumeRealtimeGameplay gameplayExecutionLag advanceGameplayStopCut
                queryGameplayStopCut requestGameplayAdvanceSettlement
                captureGameplayDelivery pauseRealtimeGameplaySettlement
                resumeRealtimeGameplaySettlement)
            set(required_symbol "?${required_name}@experimental@playback@cuexis@@")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export "
                    "cuexis::playback::experimental::${required_name}")
            endif()
        endforeach()
        # T-10: the owning settlement buffer exports exactly the members the contract names. The
        # private construction and the implementation type are absent by design.
        foreach(required_symbol IN ITEMS
                "?at@GameplaySettlementBuffer@playback@cuexis@@"
                "?dictionary@GameplaySettlementBuffer@playback@cuexis@@"
                "??0GameplaySettlementBuffer@playback@cuexis@@"
                "??1GameplaySettlementBuffer@playback@cuexis@@"
                "??4GameplaySettlementBuffer@playback@cuexis@@")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export ${required_symbol}")
            endif()
        endforeach()
        foreach(required_method IN ITEMS
                enterExecutionFence commitExecutionCandidate releaseExecutionFence
                executionFence completeExecutionClose validateExecutionControlBinding
                validateExecutionControlProof validateExecutionFrameContext
                acceptExecutionControl executionOwnerState executionStepEffects
                executionAdvanceRetention retireExecutionStep pauseExecutionStep
                resumeExecutionStep seekExecutionStep)
            set(required_symbol "?${required_method}@ExecutionHostAccess@detail@playback@cuexis@@")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export "
                    "cuexis::playback::detail::ExecutionHostAccess::${required_method}")
            endif()
        endforeach()
    elseif(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "objdump")
        foreach(required_name IN ITEMS
                fromCxcFileGameplayEntry fromGameplayPacked prepareGameplayLoad
                prepareGameplaySettlementBuffer archiveGameplay seekGameplay
                computeGameplayReconciliationIdentity beginRealtimeGameplay
                requestGameplayAdvance resumeRealtimeGameplay)
            set(required_symbol "_ZN6cuexis8playback12experimental")
            string(LENGTH "${required_name}" name_length)
            string(APPEND required_symbol "${name_length}${required_name}")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export "
                    "cuexis::playback::experimental::${required_name}")
            endif()
        endforeach()
        # T-10: the settlement buffer members the contract names. The Itanium class name is 24
        # bytes (not 25); MinGW x64 mangles `size_t` as `y`. `C1`/`D1` are the constructor and
        # destructor spellings a shared library exports.
        foreach(required_symbol IN ITEMS
                "_ZN6cuexis8playback24GameplaySettlementBufferC1EOS1_"
                "_ZN6cuexis8playback24GameplaySettlementBufferD1Ev"
                "_ZN6cuexis8playback24GameplaySettlementBufferaSEOS1_"
                "_ZNK6cuexis8playback24GameplaySettlementBuffer2atEy"
                "_ZNK6cuexis8playback24GameplaySettlementBuffer10dictionaryEv")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export ${required_symbol}")
            endif()
        endforeach()
        foreach(required_method IN ITEMS
                enterExecutionFence executionFence executionOwnerState
                executionAdvanceRetention pauseExecutionStep resumeExecutionStep
                seekExecutionStep)
            set(required_symbol "_ZN6cuexis8playback6detail19ExecutionHostAccess")
            string(LENGTH "${required_method}" method_length)
            string(APPEND required_symbol "${method_length}${required_method}")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export "
                    "cuexis::playback::detail::ExecutionHostAccess::${required_method}")
            endif()
        endforeach()
    else()
        foreach(required_name IN ITEMS
                fromCxcFileGameplayEntry fromGameplayPacked prepareGameplayLoad
                prepareGameplaySettlementBuffer archiveGameplay seekGameplay
                computeGameplayReconciliationIdentity beginRealtimeGameplay
                requestGameplayAdvance resumeRealtimeGameplay)
            string(LENGTH "${required_name}" name_length)
            set(required_symbol "_ZN6cuexis8playback12experimental${name_length}${required_name}")
            string(FIND "${required_symbol_output}" "${required_symbol}" position)
            if(position EQUAL -1)
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export "
                    "cuexis::playback::experimental::${required_name}")
            endif()
        endforeach()
        # T-10: the settlement buffer members the contract names. This branch reads `nm -D -C`, so
        # each pattern accepts the demangled spelling it prints and the platform's mangled spelling
        # as a fallback; the Itanium class name is 24 bytes and `size_t` is `m` on LP64.
        foreach(required_pattern IN ITEMS
                "GameplaySettlementBuffer::~GameplaySettlementBuffer|_ZN6cuexis8playback24GameplaySettlementBufferD1Ev"
                "GameplaySettlementBuffer::GameplaySettlementBuffer|_ZN6cuexis8playback24GameplaySettlementBufferC1EOS1_"
                "GameplaySettlementBuffer::operator=|_ZN6cuexis8playback24GameplaySettlementBufferaSEOS1_"
                "GameplaySettlementBuffer::at\\(|_ZNK6cuexis8playback24GameplaySettlementBuffer2atE[my]"
                "GameplaySettlementBuffer::dictionary\\(\\)|_ZNK6cuexis8playback24GameplaySettlementBuffer10dictionaryEv")
            if(NOT required_symbol_output MATCHES "${required_pattern}")
                message(FATAL_ERROR
                    "Experimental Playback shared library does not export ${required_pattern}")
            endif()
        endforeach()
    endif()
endif()
set(candidate_observed_experimental "")
set(candidate_observed_detail "")
set(candidate_observed_settlement "")
function(cuexis_verify_candidate_symbol_count observed_symbols namespace_suffix mangled_prefix symbol_name expected)
    set(actual 0)
    foreach(symbol IN LISTS observed_symbols)
        if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
            if(symbol MATCHES "^\\?${symbol_name}@${namespace_suffix}")
                math(EXPR actual "${actual} + 1")
            endif()
        else()
            string(LENGTH "${symbol_name}" name_length)
            string(FIND "${symbol}" "${mangled_prefix}${name_length}${symbol_name}" position)
            if(NOT position EQUAL -1)
                math(EXPR actual "${actual} + 1")
            endif()
        endif()
    endforeach()
    if(NOT actual EQUAL expected)
        message(FATAL_ERROR
            "Playback shared library exported ${actual} symbols for "
            "cuexis::playback::${namespace_suffix}${symbol_name}; expected ${expected}. "
            "Additional same-name overloads or members are not allowed.")
    endif()
endfunction()


function(cuexis_verify_candidate_symbol_pattern observed_symbols pattern expected display_name)
    set(actual 0)
    foreach(symbol IN LISTS observed_symbols)
        if(symbol MATCHES "${pattern}")
            math(EXPR actual "${actual} + 1")
        endif()
    endforeach()
    if(NOT actual EQUAL expected)
        message(FATAL_ERROR
            "Playback shared library exported ${actual} symbols for ${display_name}; expected ${expected}. "
            "Additional same-name overloads or members are not allowed.")
    endif()
endfunction()
# The owning-artifact factory is a build-only member of the candidate DLL.
# The caller derives CUEXIS_GAMEPLAY_CANDIDATE from CUEXIS_ENABLE_CHART_V5_CANDIDATE;
# that same option defines both candidate macros on Playback. Default builds keep it closed.
# Match the declaring class at the start of the symbol, never a parameter type.
if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
    set(compiled_factory_pattern "^\\?fromArtifact@CompiledSourceAccess@detail@playback@cuexis@@SA")
else()
    set(compiled_factory_pattern "^_ZN6cuexis8playback6detail20CompiledSourceAccess12fromArtifact(B5cxx11)?E")
endif()
set(compiled_factory_count 0)
set(export_count 0)
string(REPLACE "\r\n" "\n" normalized_symbol_output "${symbol_output}")
string(REPLACE "\n" ";" symbol_lines "${normalized_symbol_output}")
foreach(symbol_line IN LISTS symbol_lines)
    if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
        if(NOT symbol_line MATCHES
                "^[ \t]+[0-9]+[ \t]+[0-9A-Fa-f]+[ \t]+[0-9A-Fa-f]+[ \t]+([^ \t=]+)")
            continue()
        endif()
        set(exported_symbol "${CMAKE_MATCH_1}")
        if(CUEXIS_GAMEPLAY_CANDIDATE)
            if(exported_symbol MATCHES "@experimental@playback@cuexis@@")
                list(APPEND candidate_observed_experimental "${exported_symbol}")
            endif()
            if(exported_symbol MATCHES "@ExecutionHostAccess@detail@playback@cuexis@@")
                list(APPEND candidate_observed_detail "${exported_symbol}")
            endif()
            if(exported_symbol MATCHES "^\\?\\?[014]GameplaySettlementBuffer@playback@cuexis@@" OR
               exported_symbol MATCHES "^\\?(at|dictionary)@GameplaySettlementBuffer@playback@cuexis@@")
                list(APPEND candidate_observed_settlement "${exported_symbol}")
            endif()
        endif()
        math(EXPR export_count "${export_count} + 1")
        if(exported_symbol MATCHES "${source_credential_pattern}")
            math(EXPR source_credential_count "${source_credential_count} + 1")
            continue()
        endif()
        if(exported_symbol MATCHES "${playback_source_factory_pattern}")
            math(EXPR playback_source_factory_count "${playback_source_factory_count} + 1")
            continue()
        endif()
        foreach(forbidden_symbol IN LISTS forbidden_symbols)
            string(FIND "${exported_symbol}" "${forbidden_symbol}" forbidden_position)
            if(NOT forbidden_position EQUAL -1)
                message(FATAL_ERROR
                    "Playback shared library exported internal symbol ${forbidden_symbol}: ${exported_symbol}")
            endif()
        endforeach()
        if(exported_symbol MATCHES "^\\?\\?[014](${public_class_pattern})@" OR
           exported_symbol MATCHES
                "^\\?[^@]+@(${public_class_pattern})@playback@cuexis@@" OR
           exported_symbol MATCHES "^\\?(${public_function_pattern})@playback@cuexis@@" OR
           exported_symbol MATCHES
                "^\\?(${experimental_function_pattern})@experimental@playback@cuexis@@" OR
           exported_symbol MATCHES "^\\?[^@]+@(LaidOutFrame)@experimental@playback@cuexis@@")
            continue()
        endif()
        if(CUEXIS_GAMEPLAY_CANDIDATE AND
           exported_symbol MATCHES
                "^\\?(${candidate_detail_functions})@ExecutionHostAccess@detail@playback@cuexis@@")
            continue()
        endif()
    else()
        if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "objdump")
            # Only the PE ordinal/name pointer table. Address and import rows do not match.
            if(NOT symbol_line MATCHES "${pe_export_name_pattern}")
                continue()
            endif()
            set(exported_symbol "${CMAKE_MATCH_2}")
        else()
            if(NOT symbol_line MATCHES "[ \t][A-Za-z][ \t]+([^ \t]+)$")
                continue()
            endif()
            set(exported_symbol "${CMAKE_MATCH_1}")
            if(CUEXIS_GAMEPLAY_CANDIDATE)
                string(FIND "${exported_symbol}" "6cuexis8playback12experimental" experimental_position)
                if(NOT experimental_position EQUAL -1)
                    list(APPEND candidate_observed_experimental "${exported_symbol}")
                endif()
                string(FIND "${exported_symbol}" "6cuexis8playback6detail19ExecutionHostAccess" detail_position)
                if(NOT detail_position EQUAL -1)
                    list(APPEND candidate_observed_detail "${exported_symbol}")
                endif()
                string(FIND "${exported_symbol}" "6cuexis8playback24GameplaySettlementBuffer" settlement_position)
                if(NOT settlement_position EQUAL -1 AND exported_symbol MATCHES
                        "^_ZN[KVRrO]*6cuexis8playback24GameplaySettlementBuffer")
                    list(APPEND candidate_observed_settlement "${exported_symbol}")
                endif()
            endif()
        endif()
        if(NOT exported_symbol MATCHES "^_ZN[KVRrO]*6cuexis" AND
           NOT exported_symbol MATCHES "^_ZT[VIS]N6cuexis" AND
           NOT exported_symbol MATCHES "^_ZGVN6cuexis" AND
           NOT exported_symbol MATCHES "^_ZT[hv].*N6cuexis")
            continue()
        endif()
        math(EXPR export_count "${export_count} + 1")
        if(exported_symbol MATCHES "${source_credential_pattern}")
            math(EXPR source_credential_count "${source_credential_count} + 1")
            continue()
        endif()
        if(exported_symbol MATCHES "${playback_source_factory_pattern}")
            math(EXPR playback_source_factory_count "${playback_source_factory_count} + 1")
            continue()
        endif()
        foreach(forbidden_symbol IN LISTS forbidden_symbols)
            string(FIND "${exported_symbol}" "${forbidden_symbol}" forbidden_position)
            if(NOT forbidden_position EQUAL -1)
                message(FATAL_ERROR
                    "Playback shared library exported internal symbol ${forbidden_symbol}: ${exported_symbol}")
            endif()
        endforeach()
        if(exported_symbol MATCHES
                "^_ZN[KVRrO]*6cuexis8playback(${public_mangled_classes})" OR
           exported_symbol MATCHES "^_ZN6cuexis8playback(${public_mangled_functions})(B5cxx11)?E" OR
           exported_symbol MATCHES
                "^_ZN6cuexis8playback12experimental(${experimental_mangled_functions})(B5cxx11)?E" OR
           exported_symbol MATCHES
                "^_ZN[KVRrO]*6cuexis8playback12experimental12LaidOutFrame")
            continue()
        endif()
        if(CUEXIS_GAMEPLAY_CANDIDATE AND exported_symbol MATCHES
                "^_ZN6cuexis8playback6detail19ExecutionHostAccess(${candidate_detail_mangled_functions})")
            continue()
        endif()
    endif()
    if(CUEXIS_GAMEPLAY_CANDIDATE AND exported_symbol MATCHES "${compiled_factory_pattern}")
        math(EXPR compiled_factory_count "${compiled_factory_count} + 1")
        continue()
    endif()
    message(FATAL_ERROR "Playback shared library exported symbol outside the public allowlist: ${exported_symbol}")
endforeach()
if(export_count EQUAL 0)
    message(FATAL_ERROR "Playback shared export inspection did not parse any symbols")
endif()
if(NOT source_credential_count EQUAL 2)
    message(FATAL_ERROR
        "Playback shared library exported ${source_credential_count} symbols for "
        "cuexis::playback::detail::SourceCredentialAccess; expected exactly 2 "
        "(credential and reopen). Additional members of the class are not allowed.")
endif()
if(NOT playback_source_factory_count EQUAL 2)
    message(FATAL_ERROR
        "Playback shared library exported ${playback_source_factory_count} known private "
        "PlaybackSource factory symbols; expected exactly 2 "
        "(createCxcFileSource and createFilesystemProjectSource). These are registered "
        "internal exports from class-level dllexport; add no further private factories.")
endif()

if(CUEXIS_GAMEPLAY_CANDIDATE)
    if(NOT compiled_factory_count EQUAL 1)
        message(FATAL_ERROR
            "Playback shared library exported ${compiled_factory_count} symbols for "
            "CompiledSourceAccess::fromArtifact; expected 1.")
    endif()
    # T-08 names remain strict. The two second overloads and settlement entry below are later
    # accepted ABI additions from T-10, not part of the T-08 pre-change delta.
    string(REPLACE "|" ";" candidate_experimental_names "${candidate_experimental_functions}")
    foreach(symbol_name IN LISTS candidate_experimental_names)
        set(expected 1)
        if("${symbol_name}" STREQUAL "advanceGameplay" OR "${symbol_name}" STREQUAL "seekGameplay")
            set(expected 2)
        endif()
        cuexis_verify_candidate_symbol_count("${candidate_observed_experimental}"
            "experimental@playback@cuexis@@" "6cuexis8playback12experimental"
            "${symbol_name}" "${expected}")
    endforeach()
    string(REPLACE "|" ";" candidate_detail_names "${candidate_detail_functions}")
    foreach(symbol_name IN LISTS candidate_detail_names)
        set(expected 1)
        if("${symbol_name}" STREQUAL "enterExecutionFence")
            set(expected 2)
        endif()
        cuexis_verify_candidate_symbol_count("${candidate_observed_detail}"
            "ExecutionHostAccess@detail@playback@cuexis@@"
            "6cuexis8playback6detail19ExecutionHostAccess" "${symbol_name}" "${expected}")
    endforeach()
endif()
# GameplaySettlementBuffer is an owning T-10 value. Presence is checked above; count its public
# constructors/readers here so an extra same-name overload cannot hide behind the class allowlist.
if(CUEXIS_GAMEPLAY_CANDIDATE)
    foreach(symbol_name IN ITEMS at dictionary)
        cuexis_verify_candidate_symbol_count("${candidate_observed_settlement}"
            "GameplaySettlementBuffer@playback@cuexis@@" "6cuexis8playback24GameplaySettlementBuffer"
            "${symbol_name}" 1)
    endforeach()
    if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "dumpbin")
        set(settlement_ctor_pattern "^\\?\\?0GameplaySettlementBuffer@playback@cuexis@@")
        set(settlement_dtor_pattern "^\\?\\?1GameplaySettlementBuffer@playback@cuexis@@")
        set(settlement_move_assign_pattern "^\\?\\?4GameplaySettlementBuffer@playback@cuexis@@")
    else()
        set(settlement_ctor_pattern "^_ZN6cuexis8playback24GameplaySettlementBufferC[12]")
        set(settlement_dtor_pattern "^_ZN6cuexis8playback24GameplaySettlementBufferD[12]")
        set(settlement_move_assign_pattern "^_ZN6cuexis8playback24GameplaySettlementBufferaSE")
    endif()
    cuexis_verify_candidate_symbol_pattern("${candidate_observed_settlement}"
        "${settlement_ctor_pattern}" 1 "GameplaySettlementBuffer move constructor")
    cuexis_verify_candidate_symbol_pattern("${candidate_observed_settlement}"
        "${settlement_dtor_pattern}" 1 "GameplaySettlementBuffer destructor")
    cuexis_verify_candidate_symbol_pattern("${candidate_observed_settlement}"
        "${settlement_move_assign_pattern}" 1 "GameplaySettlementBuffer move assignment")
endif()
