add_library(cuexis_judgement_compile STATIC)
add_library(cuexis::judgement_compile ALIAS cuexis_judgement_compile)
set_target_properties(cuexis_judgement_compile PROPERTIES EXPORT_NAME InternalJudgementCompile)

target_sources(cuexis_judgement_compile
    PRIVATE
        src/beat_us_compile.cpp
        src/compiled_gameplay_row_writer.cpp
        src/compiled_gameplay_rows_builder.cpp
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
