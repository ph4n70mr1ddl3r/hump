# Client library
add_library(client_lib STATIC
    client.cpp
    random_strategy.cpp
    delay.cpp
)

target_include_directories(client_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(client_lib PUBLIC common core)

# Client executable
if(BUILD_CLIENT)
    add_executable(poker_bot main.cpp)
    target_link_libraries(poker_bot PUBLIC client_lib common core)
endif()