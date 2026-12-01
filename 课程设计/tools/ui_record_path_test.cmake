get_filename_component(root "${TEST_EXE}" DIRECTORY)
get_filename_component(name "${TEST_EXE}" NAME)
set(test_dir "${root}/棋谱路径测试")
# 用 CMake 复制已有程序，避开旧版 Windows 链接器对中文输出名的限制。
file(MAKE_DIRECTORY "${test_dir}")
file(COPY "${TEST_EXE}" DESTINATION "${test_dir}")
execute_process(COMMAND "${test_dir}/${name}" WORKING_DIRECTORY "${root}"
    COMMAND_ERROR_IS_FATAL ANY)
