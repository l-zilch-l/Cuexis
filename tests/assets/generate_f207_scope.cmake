if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
    message(FATAL_ERROR "INPUT and OUTPUT are required")
endif()

function(count_occurrences text needle output_variable)
    string(LENGTH "${text}" text_length)
    string(LENGTH "${needle}" needle_length)
    if(needle_length EQUAL 0)
        message(FATAL_ERROR "Cannot count an empty search string")
    endif()
    string(REPLACE "${needle}" "" remaining "${text}")
    string(LENGTH "${remaining}" remaining_length)
    math(EXPR count "(${text_length} - ${remaining_length}) / ${needle_length}")
    set(${output_variable} ${count} PARENT_SCOPE)
endfunction()

file(READ "${INPUT}" source)

set(fallback_point "state->fallback<Tag>()")
set(record_point "state->database.find(")
count_occurrences("${source}" "${fallback_point}" fallback_count)
count_occurrences("${source}" "${record_point}" record_count)
if(NOT fallback_count EQUAL 1)
    message(FATAL_ERROR
        "Expected exactly 1 fallback injection point, found ${fallback_count}")
endif()
if(NOT record_count EQUAL 2)
    message(FATAL_ERROR
        "Expected exactly 2 record lookup injection points, found ${record_count}")
endif()

string(REPLACE
    "${fallback_point}"
    "cuexis::assets::detail::f207_test::fallback<Tag>(*state)"
    source
    "${source}"
)
string(REPLACE
    "${record_point}"
    "cuexis::assets::detail::f207_test::find(*state, "
    source
    "${source}"
)

string(FIND "${source}" "${fallback_point}" remaining_fallback)
string(FIND "${source}" "${record_point}" remaining_record)
if(NOT remaining_fallback EQUAL -1 OR NOT remaining_record EQUAL -1)
    message(FATAL_ERROR "An injection point remained after generation")
endif()

file(WRITE "${OUTPUT}" "${source}")
