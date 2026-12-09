enable_language(RC)

# 资源清单同时生成 Windows 资源表和引擎解包表。
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/manifest.txt")
file(STRINGS "${PROJECT_SOURCE_DIR}/assets/manifest.txt" manifest_lines)
set(web_assets)
set(rapfi_assets)
set(rc_rows "")
set(engine_rows "")
foreach(line IN LISTS manifest_lines)
    if(line STREQUAL "")
        continue()
    endif()
    string(REGEX MATCH "^([0-9]+)\\|([^|]*)\\|[^|]*\\|([^|]*)$" match "${line}")
    if(NOT match)
        message(FATAL_ERROR "资源清单行格式错误: ${line}")
    endif()
    set(id "${CMAKE_MATCH_1}")
    set(name "${CMAKE_MATCH_2}")
    set(kind "${CMAKE_MATCH_3}")
    if(kind STREQUAL "web")
        list(APPEND web_assets "${PROJECT_SOURCE_DIR}/assets/web/${name}")
    elseif(kind STREQUAL "font")
        list(APPEND web_assets "${PROJECT_SOURCE_DIR}/assets/fonts/${name}")
    elseif(kind MATCHES "^rapfi(-notice)?$")
        set(rapfi_asset "${PROJECT_SOURCE_DIR}/third_party/rapfi/native/${name}")
        if(kind STREQUAL "rapfi-notice" AND NOT EXISTS "${rapfi_asset}")
            continue()
        endif()
        list(APPEND rapfi_assets "${rapfi_asset}")
    endif()
    if(kind MATCHES "^(engine|weight|rapfi|rapfi-notice)$")
        string(APPEND engine_rows "    {${id}, L\"${name}\"},\n")
    endif()
    string(APPEND rc_rows "${id} RCDATA \"@payload_rel@/${name}\"\n")
endforeach()

set(weight "${PROJECT_SOURCE_DIR}/third_party/rapfi/value-network.bin")
set(payload_rel "web-payload/$<CONFIG>")
set(payload_dir "${CMAKE_CURRENT_BINARY_DIR}/${payload_rel}")
set(payload_object "${payload_dir}/payload.obj")
string(REPLACE "@payload_rel@" "${payload_rel}" rc_rows "${rc_rows}")
file(GENERATE OUTPUT "${payload_dir}/payload.rc" CONTENT "${rc_rows}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EngineAssets.inc" CONTENT "${engine_rows}")

add_custom_command(OUTPUT "${payload_object}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${web_assets} "${payload_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:gobang_search_worker>" "$<TARGET_FILE:gomoku_neural_backend>"
        "${weight}" ${rapfi_assets} "${payload_dir}"
    COMMAND "${CMAKE_RC_COMPILER}" --input "${payload_rel}/payload.rc"
        --output "${payload_rel}/payload.obj" --output-format=coff
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS ${web_assets} ${rapfi_assets} "${weight}" "${payload_dir}/payload.rc"
        gobang_search_worker gomoku_neural_backend
    VERBATIM)
set_source_files_properties("${payload_object}" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)

add_executable(gobang WIN32 ../main.cpp GameSessions.cpp LocalServer.cpp
    ../ai/NativeEngine.cpp "${payload_object}")
target_include_directories(gobang PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
if(CMAKE_CONFIGURATION_TYPES)
    set_target_properties(gobang PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>")
else()
    set_target_properties(gobang PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
target_link_libraries(gobang PRIVATE gobang_classic ws2_32 bcrypt shell32 user32)
