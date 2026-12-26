add_library(cuexis_judgement_compile STATIC)
add_library(cuexis::judgement_compile ALIAS cuexis_judgement_compile)
set_target_properties(cuexis_judgement_compile PROPERTIES EXPORT_NAME InternalJudgementCompile)

target_sources(cuexis_judgement_compile
    PRIVATE
        # Legacy author entry points retain their existing declarations and symbols. Only their
        # implementations belong to this explicit compile-side archive; runtime queries stay in
        # cuexis_judgement so its execution kernel never links back to the author target.
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_assembler_assemble.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_prepare.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_budget.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_diff.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_diff_match.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_diff_order.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_dispatch.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_expansion.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_sources.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_validation.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_value_paths.cpp
        ${PROJECT_SOURCE_DIR}/engine/judgement/src/gameplay_plan_values.cpp
        src/beat_us_compile.cpp
        src/compiled_gameplay_row_writer.cpp
        src/compiled_gameplay_rows_builder.cpp
        src/legacy_beat_mapping.cpp
        src/legacy_prepared_view.cpp
        src/legacy_runtime_identity.cpp
)

target_include_directories(cuexis_judgement_compile
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/engine/judgement/include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/engine/judgement/runtime_include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/engine/judgement/internal>
    PRIVATE
        #  The only byte-exact structural key implementation is the running library's private
        #  header-only codec. The compile side reads it until T-10 moves it to a shared internal
        #  root; a copy would let the Reader and the Writer disagree on a compared key.
        ${PROJECT_SOURCE_DIR}/engine/judgement/src
)

target_compile_features(cuexis_judgement_compile PUBLIC cxx_std_20)

# The compile side links the running judgement library and the shared timing map; the runtime never
# links back.
target_link_libraries(cuexis_judgement_compile
    PUBLIC
        cuexis::judgement
        cuexis::timing
        cuexis::core
)
