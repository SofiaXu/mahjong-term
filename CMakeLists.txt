cmake_minimum_required(VERSION 3.16)
project(MahjongTerm CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(mahjong-term
    src/main.cpp
    src/renderer.cpp
    src/mahjong.cpp
    src/rules.cpp
    src/ai.cpp
)

# 更安全的警告开关（可选）
if (MSVC)
  target_compile_options(mahjong-term PRIVATE /W4 /utf-8)
else()
  target_compile_options(mahjong-term PRIVATE -Wall -Wextra -Wpedantic)
endif()
