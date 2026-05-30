cmake_minimum_required(VERSION 3.10)
project(BoostTests)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Boost 찾기 (header-only 또는 설치된 컴포넌트)
find_package(Boost REQUIRED COMPONENTS log log_setup)

# 서브디렉토리 추가
add_subdirectory(boost)


# macOS에서 필요한 설정
if(APPLE)
    enable_language(C)
endif()




