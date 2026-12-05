enable_language(RC)
set(web_assets index.html ui.css app.js board.js stars.js favicon.svg sky-streaks.js)
list(TRANSFORM web_assets PREPEND "${PROJECT_SOURCE_DIR}/assets/web/")
list(APPEND web_assets "${PROJECT_SOURCE_DIR}/assets/fonts/Font.ttf")
set(weight "${PROJECT_SOURCE_DIR}/third_party/rapfi/value-network.bin")
set(payload_rel "web-payload/$<CONFIG>")
set(payload_dir "${CMAKE_CURRENT_BINARY_DIR}/${payload_rel}")
set(payload_object "${payload_dir}/payload.obj")
configure_file(Payload.rc.in "${CMAKE_CURRENT_BINARY_DIR}/payload.rc.in" @ONLY)
file(GENERATE OUTPUT "${payload_dir}/payload.rc" INPUT "${CMAKE_CURRENT_BINARY_DIR}/payload.rc.in")


add_custom_command(OUTPUT "${payload_object}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${web_assets} "${payload_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:gobang_search_worker>" "$<TARGET_FILE:gomoku_neural_backend>"
        "${weight}" "${payload_dir}"
    COMMAND "${CMAKE_RC_COMPILER}" --input "${payload_rel}/payload.rc"
        --output "${payload_rel}/payload.obj" --output-format=coff
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS ${web_assets} "${weight}" "${payload_dir}/payload.rc"
        gobang_search_worker gomoku_neural_backend
    VERBATIM)
set_source_files_properties("${payload_object}" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)

add_executable(gobang WIN32 ../main.cpp GameSessions.cpp LocalServer.cpp
    ../ai/NativeEngine.cpp "${payload_object}")
if(CMAKE_CONFIGURATION_TYPES)
    set_target_properties(gobang PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>")
else()
    set_target_properties(gobang PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
target_link_libraries(gobang PRIVATE gobang_classic ws2_32 bcrypt shell32 user32)
