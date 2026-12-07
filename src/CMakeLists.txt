add_executable(${PROJECT_NAME}
    parser.cpp
    utils.cpp
    gui.cpp
    main.cpp
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Werror)
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../inc
)
target_link_libraries(${PROJECT_NAME} PRIVATE
    imgui_sdl3
    SDL3::SDL3
)

set(LOG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/exp (2026.12).htm")

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LOG_FILE}"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/exp (2026.12).htm"
    VERBATIM
)