# Embed a schema file as a sequence of adjacent raw-string literals.
#
# Why: the pinned VS2026 18.x cl accepts one long literal, but VS2022 19.44 and older cl reject a
# single string literal longer than about 16K characters with C2026 ("string too big, trailing
# characters truncated"). Adjacent string literals are concatenated at compile time, so splitting
# the embedded schema keeps the runtime std::string_view content byte-identical while remaining
# compatible with the older compiler when CUEXIS_MSVC_VSWHERE_VERSION overrides to VS2022.
#
# Usage:
#   include("${PROJECT_SOURCE_DIR}/cmake/CuexisSchemaEmbed.cmake")
#   cuexis_embed_schema_literals(<input_variable> <output_variable>)
#
# Input must be the content read with file(READ); output is a multi-line sequence of
# R"cuexis_schema(...)cuexis_schema" literals, each chunk at most 11,000 characters.
# Keep this module the single implementation: engine/json_support and engine/chart both include it.
# include_guard(GLOBAL) makes the function definition build-global exactly once even though the two
# sibling directories include the module from separate directory scopes.
include_guard(GLOBAL)

function(cuexis_embed_schema_literals schema_variable output_variable)
    set(_content "${${schema_variable}}")
    string(LENGTH "${_content}" _content_length)
    if(_content_length EQUAL 0)
        message(FATAL_ERROR "Embedded schema ${schema_variable} is empty")
    endif()
    #  Pick a raw-string delimiter that does not occur as a terminator inside the schema.
    set(_delimiter "cuexis_schema")
    set(_suffix 0)
    while(NOT _suffix EQUAL -1)
        string(FIND "${_content}" ")${_delimiter}\"" _collision)
        if(_collision EQUAL -1)
            set(_suffix -1)
        else()
            math(EXPR _suffix "${_suffix} + 1")
            set(_delimiter "cuexis_schema_${_suffix}")
        endif()
    endwhile()

    set(_literals "")
    set(_remaining "${_content}")
    string(LENGTH "${_remaining}" _remaining_length)
    #  Split at newline boundaries within 11,000 characters so every literal stays safely
    #  below the VS2022 limit.
    while(_remaining_length GREATER 0)
        if(_remaining_length GREATER 11000)
            string(SUBSTRING "${_remaining}" 0 11000 _head)
            string(FIND "${_head}" "\n" _newline_pos REVERSE)
            if(_newline_pos EQUAL -1)
                set(_chunk "${_head}")
                set(_take 11000)
            else()
                math(EXPR _take "${_newline_pos} + 1")
                string(SUBSTRING "${_remaining}" 0 ${_take} _chunk)
            endif()
        else()
            set(_chunk "${_remaining}")
            set(_take "${_remaining_length}")
        endif()
        string(APPEND _literals "R\"${_delimiter}(${_chunk})${_delimiter}\"\n")
        math(EXPR _next "${_take}")
        string(SUBSTRING "${_remaining}" ${_next} -1 _remaining)
        string(LENGTH "${_remaining}" _remaining_length)
    endwhile()
    set(${output_variable} "${_literals}" PARENT_SCOPE)
endfunction()
