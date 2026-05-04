# backend/CMakeLists.txt
#
# Two targets:
#   algoviz_core   - static library: algorithms + core types. No networking.
#                    Unit tests link against this directly.
#   algoviz_server - executable: links algoviz_core + Crow.
#
# Keeping the core in its own library is the load-bearing architectural choice:
# it forces a one-way dependency (server -> core, never the reverse) which is
# what makes algorithm logic independently testable.

add_library(algoviz_core STATIC
    src/algorithms/sorting/BubbleSort.cpp
    src/algorithms/graph/BFS.cpp
    src/algorithms/tree/BSTInsert.cpp
)
target_include_directories(algoviz_core PUBLIC include)
target_link_libraries(algoviz_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(algoviz_core PUBLIC cxx_std_17)

# ---- Server -----------------------------------------------------------------
add_executable(algoviz_server src/main.cpp)
target_link_libraries(algoviz_server
    PRIVATE
        algoviz_core
        Crow::Crow
)

# ---- Tests ------------------------------------------------------------------
if(ALGOVIZ_BUILD_TESTS)
    enable_testing()
    add_executable(test_bubble_sort tests/test_bubble_sort.cpp)
    target_link_libraries(test_bubble_sort PRIVATE algoviz_core)
    add_test(NAME bubble_sort COMMAND test_bubble_sort)
endif()
