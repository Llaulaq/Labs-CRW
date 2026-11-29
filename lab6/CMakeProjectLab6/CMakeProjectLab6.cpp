#include <coroutine>
#include <iostream>
#include <string>
#include <chrono>
#include <thread>
#include <iomanip>
#include <windows.h> // SetConsoleOutputCP, чтобы русский вывод не превращался в кашу

// ПУНКТ 1. Пример из cppreference

struct promise;

struct coroutine : std::coroutine_handle<promise>
{
    using promise_type = ::promise; // говорим компилятору, какое обещание у этой корутины
};

struct promise
{
    coroutine get_return_object() { return { coroutine::from_promise(*this) }; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
};

void task1() {
    std::cout << "\nПункт 1. Пример из cppreference, своё число = 3\n";

    coroutine h = [](int i) -> coroutine // лямбда-корутина, число передаем параметром
        {
            std::cout << i;
            co_return;
        }(3); // своё число: 3

    h.resume();  // корутина просыпается и печатает число
    h.destroy(); // убираем за собой
}

// ПУНКТ 2. Прогрессбар на корутинах

// Обещание: хранит текущий прогресс и учит корутину отдавать его наружу
struct promise_type
{
    int current_value = 0;

    auto get_return_object()
    {
        return std::coroutine_handle<promise_type>::from_promise(*this);
    }

    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}

    std::suspend_always yield_value(int value)
    {
        current_value = value;
        return {};
    }
};

// Обертка над хэндлом корутины, чтобы ей было удобно пользоваться
struct task
{
    std::coroutine_handle<promise_type> handle;

    task(std::coroutine_handle<promise_type> h) : handle(h) {}
    ~task() { if (handle) handle.destroy(); }

    void resume() { handle.resume(); }
    bool done() const { return handle.done(); }
    int get_value() const { return handle.promise().current_value; }
};

// Говорим компилятору: корутина, возвращающая task, использует наш promise_type
namespace std
{
    template<>
    struct coroutine_traits<task, int>
    {
        using promise_type = promise_type;
    };
}

// Корутинная функция
task long_computation(int steps)
{
    for (int i = 1; i <= steps; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        co_yield i; // отдаём прогресс
    }
    co_return;
}

// Функция отображения прогресса
void print_progress(int current, int total)
{
    float percent = static_cast<float>(current) / total * 100.f;
    int bar_width = 50;
    const std::string name = "ДАШКА"; // 5 букв, в UTF-8 каждая по 2 байта
    std::string bar;
    size_t pos = static_cast<size_t>(percent / 100.f * bar_width);
    for (size_t i = 0; i < pos; ++i) bar += name.substr(2 * (i % 5), 2); // вместо '=' заполняем именем
    if (pos > 0) { bar.erase(bar.size() - 2); bar += '>'; } // последняя буква превращается в стрелку
    bar += std::string(bar_width - pos, ' ');

    std::cout << "\r[" << bar << "] " << std::fixed << std::setprecision(1) << percent << "%";
    std::flush(std::cout);
}

void task2() {
    std::cout << "\nПункт 2. Прогрессбар с именем\n";

    constexpr int TOTAL_STEPS = 100;
    auto coro = long_computation(TOTAL_STEPS);

    while (!coro.done())
    {
        coro.resume();
        int progress = coro.get_value();
        print_progress(progress, TOTAL_STEPS);
        std::this_thread::yield();
    }
    std::cout << "\nDONE" << std::endl;
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    setlocale(LC_ALL, ".UTF-8");

    task1();
    task2();

    system("pause");
    return 0;
}
