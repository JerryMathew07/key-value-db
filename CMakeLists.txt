cmake_minimum_required(VERSION 3.16)

project(key_value_db LANGUAGES CXX)

add_executable(kvdb
    main.cpp
    src/command_parser.cpp
    src/database.cpp
    src/key_value_store.cpp
    src/log_writer.cpp
    src/log_recovery.cpp
    src/log_replay.cpp
    src/log_record.cpp
    src/checksum.cpp
    src/file_io.cpp
    src/log_compaction.cpp
)

target_include_directories(kvdb PRIVATE include)
target_compile_features(kvdb PRIVATE cxx_std_17)
set_target_properties(kvdb PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(kvdb PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)

if(BUILD_TESTING)
    add_executable(key_value_store_tests
        tests/key_value_store_test.cpp
        src/key_value_store.cpp
    )

    target_include_directories(key_value_store_tests PRIVATE include)
    target_compile_features(key_value_store_tests PRIVATE cxx_std_17)

    set_target_properties(key_value_store_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(key_value_store_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )

    add_test(
        NAME key_value_store
        COMMAND key_value_store_tests
    )

    add_executable(command_parser_tests
        tests/command_parser_test.cpp
        src/command_parser.cpp
    )

    target_include_directories(command_parser_tests PRIVATE include)

    target_compile_features(command_parser_tests PRIVATE cxx_std_17)

    set_target_properties(command_parser_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(command_parser_tests PRIVATE
        -Wall -Wextra -Wpedantic
    )

    add_test(
        NAME command_parser
        COMMAND command_parser_tests
    )

    add_executable(log_record_tests
        tests/log_record_test.cpp
        src/log_record.cpp
        src/checksum.cpp
    )

    target_include_directories(log_record_tests PRIVATE include)

    target_compile_features(log_record_tests PRIVATE cxx_std_17)

    set_target_properties(log_record_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(log_record_tests PRIVATE
        -Wall -Wextra -Wpedantic
    )

    add_test(
        NAME log_record
        COMMAND log_record_tests
    )

    add_executable(log_writer_tests
        tests/log_writer_test.cpp
        src/log_writer.cpp
        src/log_record.cpp
        src/checksum.cpp
        src/file_io.cpp
    )

    target_include_directories(log_writer_tests PRIVATE include)

    target_compile_features(log_writer_tests PRIVATE cxx_std_17)

    set_target_properties(log_writer_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(log_writer_tests PRIVATE
        -Wall -Wextra -Wpedantic
    )

    add_test(
        NAME log_writer
        COMMAND log_writer_tests
    )

    add_executable(log_replay_tests
        tests/log_replay_test.cpp
        src/log_replay.cpp
        src/log_record.cpp
        src/checksum.cpp
        src/key_value_store.cpp
    )

    target_include_directories(log_replay_tests PRIVATE include)

    target_compile_features(log_replay_tests PRIVATE cxx_std_17)

    set_target_properties(log_replay_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(log_replay_tests PRIVATE
        -Wall -Wextra -Wpedantic
    )

    add_test(
        NAME log_replay
        COMMAND log_replay_tests
    )

    add_executable(log_recovery_tests
        tests/log_recovery_test.cpp
        src/log_recovery.cpp
        src/log_replay.cpp
        src/log_writer.cpp
        src/log_record.cpp
        src/checksum.cpp
        src/key_value_store.cpp
        src/file_io.cpp
    )

    target_include_directories(log_recovery_tests PRIVATE include)

    target_compile_features(log_recovery_tests PRIVATE cxx_std_17)

    set_target_properties(log_recovery_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(log_recovery_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )

    add_test(
        NAME log_recovery
        COMMAND log_recovery_tests
    )

    add_executable(database_tests
        tests/database_test.cpp
        src/database.cpp
        src/key_value_store.cpp
        src/log_writer.cpp
        src/log_recovery.cpp
        src/log_replay.cpp
        src/log_record.cpp
        src/checksum.cpp
        src/file_io.cpp
        src/log_compaction.cpp
    )

    target_include_directories (database_tests PRIVATE include)

    target_compile_features(database_tests PRIVATE cxx_std_17)

    set_target_properties(database_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(database_tests PRIVATE
       -Wall
       -Wextra
       -Wpedantic
    )

    add_test(
        NAME database
        COMMAND database_tests
    )

    add_executable(log_compaction_tests
        tests/log_compaction_test.cpp
        src/database.cpp
        src/key_value_store.cpp
        src/log_writer.cpp
        src/file_io.cpp
        src/log_compaction.cpp
        src/log_recovery.cpp
        src/log_replay.cpp
        src/log_record.cpp
        src/checksum.cpp
    )

    target_include_directories(log_compaction_tests PRIVATE include)

    target_compile_features(log_compaction_tests PRIVATE cxx_std_17)

    set_target_properties(log_compaction_tests PROPERTIES
        CXX_EXTENSIONS OFF
    )

    target_compile_options(log_compaction_tests PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )

    add_test(
        NAME log_compaction
        COMMAND log_compaction_tests
    )

endif()
