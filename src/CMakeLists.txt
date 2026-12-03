add_executable(${PROJECT_NAME} fileio.cpp parser.cpp main.cpp)

set(LOG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/exp (2026.12).htm")

add_custom_command(TARGET rq_counter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LOG_FILE}"
            "$<TARGET_FILE_DIR:rq_counter>/exp (2026.12).htm"
    VERBATIM
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Werror)

target_include_directories(${PROJECT_NAME} PRIVATE
${CMAKE_CURRENT_SOURCE_DIR}/../inc
)