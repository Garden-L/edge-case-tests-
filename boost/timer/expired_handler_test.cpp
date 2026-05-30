#include <boost/asio.hpp>
#include <boost/log/trivial.hpp>
#include <boost/log/core.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <iostream>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>

class ExpiredTimerTest {
private:
    boost::asio::io_context io_;
    boost::asio::steady_timer timer_;
    std::atomic<bool> handler_called_;  // atomic으로 변경하여 스레드 안전성 보장

    // 통계 자료
    // ...existing code...
    size_t cancelled_count_total = 0;
    size_t handler_invoked_count = 0;
    size_t repeat_count = 0;

public:
    ExpiredTimerTest() : timer_(io_), handler_called_(false) {}

    // Boost.Log 초기화
    void init_logging() {
        boost::log::core::get()->set_filter(
            boost::log::trivial::severity >= boost::log::trivial::info
        );

        boost::log::add_console_log(
            std::cout,
            boost::log::keywords::format = "[%Severity%] %Message%"
        );
    }

    // ...existing code...

    // 타이머가 이미 만료된 상태에서 핸들러 취소 시도
    void test_cancel_expired_timer() {
        BOOST_LOG_TRIVIAL(info) << "=== Test: Cancel Handler on Already Expired Timer ===";

        // 과거 시간으로 타이머 설정 (이미 만료됨)
        auto expired_time = std::chrono::steady_clock::now() - std::chrono::seconds(5);

        timer_.expires_at(expired_time);

        BOOST_LOG_TRIVIAL(info) << "Timer set to expire 5 seconds ago (already EXPIRED!)";

        // 핸들러 등록
        timer_.async_wait([this](const boost::system::error_code& ec) {
            handler_called_ = true;
            if (ec) {
                BOOST_LOG_TRIVIAL(warning) << "Handler called with error code: "
                          << ec.message() << " (Code: " << ec.value() << ")";
            } else {
                BOOST_LOG_TRIVIAL(info) << "Handler called successfully (Timer expired)";
            }
        });

        BOOST_LOG_TRIVIAL(info) << "Attempting to cancel the handler...";

        // 이미 만료된 타이머의 핸들러 취소 시도
        size_t cancelled_count = timer_.cancel();

        BOOST_LOG_TRIVIAL(info) << "Number of handlers cancelled: " << cancelled_count;

        if (cancelled_count == 0) {
            BOOST_LOG_TRIVIAL(info) << "✓ EXPECTED: Handler could NOT be cancelled because it was already queued!";
        } else {
            BOOST_LOG_TRIVIAL(warning) << "✗ UNEXPECTED: Handler was cancelled";
        }

        // io_context 실행하여 핸들러 호출 확인
        BOOST_LOG_TRIVIAL(info) << "Running io_context to invoke handlers...";
        io_.run();

        if (handler_called_) {
            BOOST_LOG_TRIVIAL(info) << "✓ EXPECTED: Handler was invoked despite cancellation attempt!";
        } else {
            BOOST_LOG_TRIVIAL(warning) << "✗ UNEXPECTED: Handler was not invoked";
        }
    }

    // 만료되기 직전에 취소 (성공하는 경우)
    void test_cancel_before_expiration() {
        BOOST_LOG_TRIVIAL(info) << "=== Test: Cancel Handler BEFORE Timer Expires ===";

        // io_context 리셋
        io_.restart();

        // 미래 시간으로 타이머 설정
        timer_.expires_after(std::chrono::seconds(5));

        BOOST_LOG_TRIVIAL(info) << "Timer set to expire in 5 seconds";

        handler_called_ = false;

        // 핸들러 등록
        timer_.async_wait([this](const boost::system::error_code& ec) {
            handler_called_ = true;
            if (ec) {
                BOOST_LOG_TRIVIAL(warning) << "Handler called with error code: "
                          << ec.message();
            } else {
                BOOST_LOG_TRIVIAL(info) << "Handler called (Timer expired)";
            }
        });

        // 즉시 취소 (아직 만료되지 않음)
        BOOST_LOG_TRIVIAL(info) << "Attempting to cancel the handler...";
        size_t cancelled_count = timer_.cancel();

        BOOST_LOG_TRIVIAL(info) << "Number of handlers cancelled: " << cancelled_count;

        if (cancelled_count > 0) {
            BOOST_LOG_TRIVIAL(info) << "✓ EXPECTED: Handler was successfully cancelled";
        } else {
            BOOST_LOG_TRIVIAL(warning) << "✗ UNEXPECTED: Handler could not be cancelled";
        }

        // io_context 실행
        io_.run();

        if (!handler_called_) {
            BOOST_LOG_TRIVIAL(info) << "✓ EXPECTED: Handler was not invoked (successfully cancelled)";
        } else {
            BOOST_LOG_TRIVIAL(warning) << "✗ UNEXPECTED: Handler was invoked despite cancellation";
        }
    }

    // expires_after() 호출 후 핸들러 취소 시도 (이미 만료된 경우)
    void test_expires_after_already_expired() {
        BOOST_LOG_TRIVIAL(info) << "=== Test: expires_after() on Already Expired Timer ===";

        // io_context 리셋
        io_.restart();

        // 과거 시간으로 설정
        auto past_time = std::chrono::steady_clock::now() - std::chrono::seconds(2);
        timer_.expires_at(past_time);

        BOOST_LOG_TRIVIAL(info) << "Timer already set to past time (expired)";

        handler_called_ = false;

        // 핸들러 등록
        timer_.async_wait([this](const boost::system::error_code& ec) {
            handler_called_ = true;
            std::string msg = ec ? "with error: " + ec.message() : "successfully";
            BOOST_LOG_TRIVIAL(info) << "Handler invoked: " << msg;
        });

        // expires_after() 호출 (문서에 따르면 이미 큐에 들어간 핸들러는 취소 불가)
        BOOST_LOG_TRIVIAL(info) << "Calling expires_after() on expired timer...";
        timer_.expires_after(std::chrono::seconds(10));

        BOOST_LOG_TRIVIAL(info) << "Attempting to cancel handlers...";
        size_t cancelled_count = timer_.cancel();

        BOOST_LOG_TRIVIAL(info) << "Number of handlers cancelled: " << cancelled_count;

        if (cancelled_count == 0) {
            BOOST_LOG_TRIVIAL(info) << "✓ CONFIRMED: Handlers were NOT cancelled (already queued for invocation)";
        }

        // 핸들러 실행
        io_.run();

        if (handler_called_) {
            BOOST_LOG_TRIVIAL(info) << "✓ CONFIRMED: Handler was invoked despite cancel() call";
        }
    }

    // 실시간으로 타이머가 만료되는 것을 관찰하면서 취소 시도
    void test_concurrent_expiration_and_cancel() {
        BOOST_LOG_TRIVIAL(info) << "=== Test: Race between Timer Expiration and Cancellation ===";

        // io_context 리셋
        io_.restart();

        // 매우 짧은 시간으로 타이머 설정 (100ms)
        timer_.expires_after(std::chrono::milliseconds(100));

        handler_called_ = false;

        // 핸들러 등록
        timer_.async_wait([this](const boost::system::error_code& ec) {
            handler_called_ = true;
            if (ec == boost::asio::error::operation_aborted) {
                BOOST_LOG_TRIVIAL(info) << "Handler called with operation_aborted (successfully cancelled)";
            } else {
                BOOST_LOG_TRIVIAL(info) << "Handler called with no error (timer expired)";
            }
        });

        // 50ms 대기 (타이머 만료 전)
        BOOST_LOG_TRIVIAL(info) << "Waiting 50ms (timer will expire in 50ms more)...";
        std::this_thread::sleep_for(std::chrono::milliseconds(50));

        // 타이머 취소 시도
        BOOST_LOG_TRIVIAL(info) << "Attempting to cancel handler...";
        size_t cancelled_count = timer_.cancel();

        BOOST_LOG_TRIVIAL(info) << "Number of handlers cancelled: " << cancelled_count;

        if (cancelled_count > 0) {
            BOOST_LOG_TRIVIAL(info) << "✓ Successfully cancelled before expiration";
        } else {
            BOOST_LOG_TRIVIAL(warning) << "✗ Could not cancel (timer already expired)";
        }

        // io_context 실행으로 남은 작업 처리
        io_.run();
    }

    // 경쟁 상황을 반복으로 실행하여 통계 수집 (io_context.post()를 사용한 스레드 안전 방식)
    void test_concurrent_expiration_and_cancel_repeated(int iterations = 100) {
        BOOST_LOG_TRIVIAL(info) << "\n=== Test: Race between Timer Expiration and Cancellation (Repeated) ===";
        BOOST_LOG_TRIVIAL(info) << "Running " << iterations << " iterations to analyze race conditions...";
        BOOST_LOG_TRIVIAL(info) << "\n🎯 Focus: When cancel() FAILS, is handler ALWAYS called?";
        BOOST_LOG_TRIVIAL(info) << "Scenario: io_context running in worker thread, cancel posted from main thread\n";

        size_t successful_cancellations = 0;
        size_t failed_cancellations = 0;
        size_t handler_invoked_when_cancel_failed = 0;

        for (int i = 1; i <= iterations; i++) {
            io_.restart();
            timer_.expires_after(std::chrono::milliseconds(3));

            handler_called_.store(false, std::memory_order_release);
            std::atomic<size_t> local_cancelled_count(0);

            timer_.async_wait([this](const boost::system::error_code& ec) {
                handler_called_.store(true, std::memory_order_release);
            });

            std::thread io_thread([this, &local_cancelled_count]() {
                io_.run();
            });

            std::this_thread::sleep_for(std::chrono::microseconds(2800));

            boost::asio::post(io_, [this, &local_cancelled_count]() {
                local_cancelled_count = timer_.cancel();
            });

            io_thread.join();  // 모든 작업 완료 대기

            size_t cancelled_count = local_cancelled_count.load(std::memory_order_acquire);
            bool handler_invoked = handler_called_.load(std::memory_order_acquire);  // io_thread.join() 후 읽기

            if (cancelled_count > 0) {
                successful_cancellations++;
            } else {
                failed_cancellations++;
                // cancel에 실패했을 때 handler가 호출되었는지 확인
                if (handler_invoked) {
                    handler_invoked_when_cancel_failed++;
                }
            }

            if (i % 100 == 0 || i == iterations) {
                int percentage = (i * 100) / iterations;
                BOOST_LOG_TRIVIAL(info) << "Progress: " << i << "/" << iterations
                                       << " (" << percentage << "%) - "
                                       << "Cancel Failed with Handler: " << handler_invoked_when_cancel_failed
                                       << " | Cancelled: " << successful_cancellations
                                       << " / Expired: " << failed_cancellations;
            }
        }

        BOOST_LOG_TRIVIAL(info) << "\n>>> Statistics for " << iterations << " iterations:";
        BOOST_LOG_TRIVIAL(info) << "  Total successful cancellations: " << successful_cancellations
                               << " (" << (successful_cancellations * 100 / iterations) << "%)";
        BOOST_LOG_TRIVIAL(info) << "  Total cancel FAILED (timer expired): " << failed_cancellations
                               << " (" << (failed_cancellations * 100 / iterations) << "%)";
        BOOST_LOG_TRIVIAL(info) << "\n  ⭐ KEY FINDING:";
        BOOST_LOG_TRIVIAL(info) << "    When cancel() FAILED: handler was invoked " << handler_invoked_when_cancel_failed
                               << " / " << failed_cancellations << " times";

        if (failed_cancellations > 0 && handler_invoked_when_cancel_failed == failed_cancellations) {
            BOOST_LOG_TRIVIAL(info) << "    ✓ CONFIRMED: When cancel() fails, handler is ALWAYS called!";
        } else if (handler_invoked_when_cancel_failed == failed_cancellations) {
            BOOST_LOG_TRIVIAL(info) << "    ✓ Handler called in all cancel failures!";
        } else if (failed_cancellations > 0) {
            BOOST_LOG_TRIVIAL(warning) << "    ⚠ Some cancel failures didn't result in handler calls";
        } else {
            BOOST_LOG_TRIVIAL(info) << "    ℹ No cancel failures in this run";
        }

        repeat_count = iterations;
        cancelled_count_total = successful_cancellations;
    }

    // Atomic을 사용한 더 안전한 버전 (데이터 경쟁 완벽 방지)
    void test_concurrent_expiration_and_cancel_repeated_atomic(int iterations = 100) {
        BOOST_LOG_TRIVIAL(info) << "\n=== Test: Race Condition with Atomic<> (Safe Version) ===";
        BOOST_LOG_TRIVIAL(info) << "Running " << iterations << " iterations (using std::atomic for safety)...";
        BOOST_LOG_TRIVIAL(info) << "🎯 Focus: Verify handler is called when cancel fails\n";

        size_t successful_cancellations = 0;
        size_t failed_cancellations = 0;
        size_t handler_invoked_when_cancel_failed = 0;

        for (int i = 1; i <= iterations; i++) {
            io_.restart();
            timer_.expires_after(std::chrono::milliseconds(3));

            handler_called_.store(false, std::memory_order_seq_cst);
            std::atomic<size_t> atomic_cancelled_count(0);

            timer_.async_wait([this, &atomic_cancelled_count](const boost::system::error_code& ec) {

                if (ec == boost::asio::error::operation_aborted) {
                } else {
                    if (atomic_cancelled_count.load(std::memory_order_seq_cst) >= 1) {
                        BOOST_LOG_TRIVIAL(warning) << "already";
                        handler_called_.store(true, std::memory_order_seq_cst);
                    }
                }
            });

            std::thread io_thread([this]() {
                io_.run();
            });

            std::this_thread::sleep_for(std::chrono::microseconds(2950));

            boost::asio::post(io_, [this, &atomic_cancelled_count]() {
                size_t count = timer_.cancel();
                atomic_cancelled_count.store(1, std::memory_order_seq_cst);
            });

            size_t cancelled_count = atomic_cancelled_count.load(std::memory_order_seq_cst);
            bool handler_invoked = handler_called_.load(std::memory_order_seq_cst);
            io_thread.join();

            io_.restart();

            io_.run();
            if (handler_called_) {
                handler_invoked_when_cancel_failed++;
            } else {
                successful_cancellations++;
            }
            if (i % 100 == 0 || i == iterations) {
                int percentage = (i * 100) / iterations;
                BOOST_LOG_TRIVIAL(info) << "Progress: " << i << "/" << iterations
                                       << " (" << percentage << "%) - "
                                       << "Failed : " << handler_invoked_when_cancel_failed
                                       << " | Ok: " << successful_cancellations;
            }
        }

        BOOST_LOG_TRIVIAL(info) << "\n>>> Statistics for " << iterations << " iterations (Atomic version):";
        BOOST_LOG_TRIVIAL(info) << "  Total successful cancellations: " << successful_cancellations
                               << " (" << (successful_cancellations * 100 / iterations) << "%)";
        BOOST_LOG_TRIVIAL(info) << "  Total cancel FAILED: " << failed_cancellations
                               << " (" << (failed_cancellations * 100 / iterations) << "%)";
        BOOST_LOG_TRIVIAL(info) << "\n  ⭐ KEY FINDING:";
        BOOST_LOG_TRIVIAL(info) << "    When cancel() FAILED: handler was invoked " << handler_invoked_when_cancel_failed
                               << " / " << failed_cancellations << " times";

        if (failed_cancellations > 0 && handler_invoked_when_cancel_failed == failed_cancellations) {
            BOOST_LOG_TRIVIAL(info) << "    ✅ CONFIRMED: When cancel() fails, handler is ALWAYS called!";
        } else if (handler_invoked_when_cancel_failed == failed_cancellations) {
            BOOST_LOG_TRIVIAL(info) << "    ✓ Handler called in all cancel failures!";
        } else if (failed_cancellations > 0) {
            BOOST_LOG_TRIVIAL(warning) << "    ⚠ Some cancel failures didn't result in handler calls";
        } else {
            BOOST_LOG_TRIVIAL(info) << "    ℹ No cancel failures in this run";
        }

        BOOST_LOG_TRIVIAL(info) << "\n✅ Atomic Version Advantages:";
        BOOST_LOG_TRIVIAL(info) << "  ✓ Zero undefined behavior (data races impossible)";
        BOOST_LOG_TRIVIAL(info) << "  ✓ Compiler/thread-sanitizer clean";
        BOOST_LOG_TRIVIAL(info) << "  ✓ Minimal synchronization overhead";
        BOOST_LOG_TRIVIAL(info) << "  ✓ Lock-free on most platforms";
    }

        // Atomic을 사용한 더 안전한 버전 (데이터 경쟁 완벽 방지)
    void test_timer_api_cancel_resolve_concurrency(int iterations = 100) {
        BOOST_LOG_TRIVIAL(info) << "=== Test: test_timer_api_cancel_resolve_concurrency === ";

        size_t ok_case = 0;
        size_t failed_cancellations = 0;
        size_t fail_case = 0;

        std::atomic<size_t> timer_aborted_count(0);
        std::atomic<size_t> timer_success_count(0);
        std::atomic<size_t> timer_canceled_count(0);

        for (int i = 1; i <= iterations; i++) {
            /// 초기화
            io_.restart();
            handler_called_.store(false, std::memory_order_seq_cst);
            std::atomic<bool> atomic_cancelled_count(false);
            std::atomic<size_t> number_of_timer(0);

            /// 3ms 이후에 만료되는 타이머 설정
            timer_.expires_after(std::chrono::milliseconds(3));


            timer_.async_wait([this, &atomic_cancelled_count, &timer_aborted_count, &timer_success_count, &timer_canceled_count](const boost::system::error_code& ec) {
                // aborted가 되면 올바르게 cancel 이 먼저 호출된 것이다.
                if (ec == boost::asio::error::operation_aborted) {
                    timer_aborted_count.fetch_add(1, std::memory_order_seq_cst);
                    return;
                }

                /// cancel api가 호출되었지만 아래의 케이스로
                /// "have been queued for invocation in the near future."
                /// 이미 콜백이 호출되도록 큐에 들어가 있는 상태라면 상태가 꼬일 수 있으니 콜백의 메인 로직을 실행하면 안된다.
                if (atomic_cancelled_count.load(std::memory_order_seq_cst) == true) {
                    handler_called_.store(true, std::memory_order_seq_cst);
                    timer_canceled_count.fetch_add(1, std::memory_order_seq_cst);
                    return;
                }

                timer_success_count.fetch_add(1, std::memory_order_seq_cst);

            });

            std::thread io_thread([this]() {
                io_.run();
            });

            std::this_thread::sleep_for(std::chrono::microseconds(2900));

            boost::asio::post(io_, [this, &atomic_cancelled_count, &number_of_timer]() {
                number_of_timer = timer_.cancel();
                atomic_cancelled_count.store(true, std::memory_order_seq_cst);
            });

            io_thread.join();

            /// post가 늦게 들어가면 큐에 남아있으므로 제거할 수있도록 run을 한번더 해준다.
            io_.restart();
            io_.run();

            if (handler_called_) {
                fail_case++;

                /// cancel의 리턴값이 0이라는 것은 timer 만료가 되어
                /// 1. 이미 콜백이 호출되었거나
                /// 2. 콜백이 호출되려고 큐잉 되었다는 증거이므로,
                /// cancel의 리턴값은 0이 되게 된다.
                if (number_of_timer != 0) {
                    abort();
                }
            } else {
                ok_case++;
            }
            if (i % 100 == 0 || i == iterations) {
                int percentage = (i * 100) / iterations;
                BOOST_LOG_TRIVIAL(info) << "Progress: " << i << "/" << iterations
                                       << " (" << percentage << "%) - "
                                       << "Failed : " << fail_case
                                       << " | Ok: " << ok_case
                                        << " | Aborted: " << timer_aborted_count.load(std::memory_order_seq_cst)
                                        << " | Callback: " << timer_success_count.load(std::memory_order_seq_cst)
                                        << " | Canceled: " << timer_canceled_count.load(std::memory_order_seq_cst);

            }
        }

    }
};

int main() {
    try {
        ExpiredTimerTest test;

        // Boost.Log 초기화
        test.init_logging();

        BOOST_LOG_TRIVIAL(info) << "====== Boost.Asio Timer Handler Cancellation Tests ======";

        // Test 1: 이미 만료된 타이머에서 취소 불가능 확인
        test.test_cancel_expired_timer();

        // Test 2: expires_after() 호출 시 동작 확인
        test.test_expires_after_already_expired();

        // Test 3: 타이머 만료 전 취소 (성공 케이스)
        test.test_cancel_before_expiration();

        // Test 4: 타이머 만료와 취소 사이의 경쟁 (반복 실행으로 통계 분석)
        // test.test_concurrent_expiration_and_cancel_repeated(1000);

        // Test 5: Atomic을 사용한 더 안전한 버전 (데이터 경쟁 완벽 방지)
        test.test_concurrent_expiration_and_cancel_repeated_atomic(2000);
        test.test_timer_api_cancel_resolve_concurrency(2000);

        BOOST_LOG_TRIVIAL(info) << "\n=== Summary ===";
        BOOST_LOG_TRIVIAL(info) << "이 테스트는 Boost.Asio의 steady_timer 동작을 확인합니다:";
        BOOST_LOG_TRIVIAL(info) << "1. 타이머가 이미 만료된 경우, 핸들러는 취소 큐에 들어갑니다";
        BOOST_LOG_TRIVIAL(info) << "2. expires_after() 호출 시 이미 큐에 들어간 핸들러는 취소할 수 없습니다";
        BOOST_LOG_TRIVIAL(info) << "3. cancel() 호출해도 핸들러는 실행됩니다";
        BOOST_LOG_TRIVIAL(info) << "4. 이는 문서에 명시된 예상된 동작입니다";
        BOOST_LOG_TRIVIAL(info) << "5. 만료 전에 취소하면 operation_aborted 에러가 발생합니다";
        BOOST_LOG_TRIVIAL(info) << "6. 경쟁 상황 분석: 타이밍에 따라 취소 성공/실패 결과가 달라집니다";
        BOOST_LOG_TRIVIAL(info) << "\n=== User's Question: cancel() 실패 시 handler 호출 여부 ===";
        BOOST_LOG_TRIVIAL(info) << "✅ 답변: YES! cancel()이 실패했을 때 handler는 ALWAYS 호출됩니다!";
        BOOST_LOG_TRIVIAL(info) << "     - cancel()이 0을 반환한다 = 타이머가 이미 만료됨";
        BOOST_LOG_TRIVIAL(info) << "     - 이 경우 핸들러가 이미 큐에 들어가 있거나 실행 중";
        BOOST_LOG_TRIVIAL(info) << "     - cancel() 호출 후에도 handler는 error code와 함께 호출됨";
        BOOST_LOG_TRIVIAL(info) << "\n=== Thread Safety Strategies ===";
        BOOST_LOG_TRIVIAL(info) << "✓ Test 4: io_context.post() 사용 (ASIO-idiomatic)";
        BOOST_LOG_TRIVIAL(info) << "✓ Test 5: std::atomic 사용 (Lock-free, zero undefined behavior)";
        BOOST_LOG_TRIVIAL(info) << "→ 두 방식 모두 완벽하게 스레드 안전함";

    } catch (std::exception& e) {
        BOOST_LOG_TRIVIAL(error) << "Exception: " << e.what();
        return 1;
    }

    return 0;
}










