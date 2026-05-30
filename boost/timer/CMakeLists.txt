# Timer 테스트 모듈
set(TIMER_TEST_NAME expired_handler_test)

# 실행 파일 생성
add_executable(${TIMER_TEST_NAME} expired_handler_test.cpp)

# Boost 포함 디렉토리 설정
target_include_directories(${TIMER_TEST_NAME} PRIVATE ${Boost_INCLUDE_DIRS})

# Boost.Log 라이브러리 링크
find_package(Boost REQUIRED COMPONENTS log log_setup)
target_link_libraries(${TIMER_TEST_NAME} PRIVATE Boost::log Boost::log_setup)

# macOS에서 필요한 설정
if(APPLE)
    target_link_libraries(${TIMER_TEST_NAME} PRIVATE pthread)
endif()



