#include <atomic>
#include <chrono>
#include <clocale>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <thread>
#include <vector>
#include <windows.h> // SetConsoleOutputCP, чтобы русский вывод не превращался в кашу
#include <psapi.h>   // GetProcessMemoryInfo для подсчета памяти

struct Position {
    double x;
    double y;
};

constexpr std::size_t SEGMENT_COUNT = 100;
constexpr double STEP = 4.0 / SEGMENT_COUNT;
constexpr double EPSILON = 1e-9;
constexpr std::size_t READER_COUNT = 4;
constexpr std::uint32_t RANDOM_SEED = 42;
constexpr auto TEST_DURATION = std::chrono::seconds(30);
constexpr auto MEMORY_SAMPLE_INTERVAL = std::chrono::milliseconds(100);

class LockFreeStack {
public:
    struct Node {
        Node(const Position& position, std::size_t index, Node* next)
            : position(position), index(index), next(next) {
        }

        const Position position;
        const std::size_t index;
        Node* next; // Меняется только у нового узла до публикации в стеке
    };

    class ReaderGuard {
    public:
        explicit ReaderGuard(LockFreeStack& stack) : stack(stack) {
            stack.active_readers.fetch_add(1);
        }

        ~ReaderGuard() {
            stack.active_readers.fetch_sub(1);
        }

    private:
        LockFreeStack& stack;
    };

    LockFreeStack() = default;

    ~LockFreeStack() {
        for (Node* node : retired_nodes) {
            delete node;
        }

        Node* current = head.load();
        while (current != nullptr) {
            Node* next = current->next;
            delete current;
            current = next;
        }
    }

    LockFreeStack(const LockFreeStack&) = delete;
    LockFreeStack& operator=(const LockFreeStack&) = delete;

    void push(const Position& position, std::size_t index) {
        Node* old_head = head.load();
        Node* new_node = new Node(position, index, old_head);

        // CAS публикует узел: либо он стал вершиной, либо пробуем снова
        while (!head.compare_exchange_weak(old_head, new_node)) {
            new_node->next = old_head;
        }
    }

    bool pop(Position& position) {
        Node* old_head = head.load();

        while (old_head != nullptr &&
            !head.compare_exchange_weak(old_head, old_head->next)) {
        }

        if (old_head == nullptr) {
            return false; // Из пустого стека даже ракету не достать
        }

        position = old_head->position;
        retire(old_head);
        return true;
    }

    const Node* snapshot() const {
        return head.load();
    }

    bool is_lock_free() const {
        return head.is_lock_free();
    }

private:
    void retire(Node* node) {
        retired_nodes.push_back(node);

        // Читатель сначала увеличивает счетчик и только потом берет вершину.
        // Если здесь виден ноль, никто не обходит уже снятые со стека узлы.
        if (active_readers.load() != 0) {
            return;
        }

        for (Node* retired : retired_nodes) {
            delete retired;
        }
        retired_nodes.clear();
    }

    std::atomic<Node*> head{ nullptr };
    std::atomic<std::size_t> active_readers{ 0 };
    std::vector<Node*> retired_nodes; // К нему обращается только пишущий поток
};

bool is_consistent(const LockFreeStack::Node* snapshot) {
    bool first = true;
    Position previous{};
    std::size_t previous_index = 0;

    for (const auto* current = snapshot; current != nullptr; current = current->next) {
        const Position& point = current->position;

        if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
            return false;
        }

        if (current->index > SEGMENT_COUNT ||
            point.x < -EPSILON || point.x > 4.0 + EPSILON ||
            point.y < -EPSILON || point.y > 4.0 + EPSILON) {
            return false;
        }

        const double expected_x = 4.0 * current->index / SEGMENT_COUNT;
        const double expected_y = -point.x * point.x + 4.0 * point.x;

        if (std::abs(point.x - expected_x) > EPSILON ||
            std::abs(point.y - expected_y) > EPSILON) {
            return false;
        }

        if (!first) {
            // Вершина - самая новая точка, поэтому x должен уменьшаться
            if (current->index + 1 != previous_index ||
                std::abs(previous.x - point.x - STEP) > EPSILON) {
                return false;
            }
        }

        previous = point;
        previous_index = current->index;
        first = false;
    }

    return true; // Пустой стек тоже считается корректным
}

struct ReaderStats {
    std::uint64_t versions_read = 0;
    std::uint64_t consistency_errors = 0;
};

struct MemoryStats {
    long double total_bytes = 0.0L;
    std::size_t samples = 0;
    std::size_t peak_bytes = 0;
};

void writer(LockFreeStack& stack, std::atomic<bool>& running,
    std::uint64_t& published_versions) {
    std::mt19937 random(RANDOM_SEED);
    std::uniform_int_distribution<int> additions(1, 12);
    std::uniform_int_distribution<int> removals(1, 8);

    while (running.load()) {
        const int add_count = additions(random);

        for (int i = 0; i < add_count; ++i) {
            const auto* top = stack.snapshot();
            const std::size_t next_index = top == nullptr ? 0 : top->index + 1;

            if (next_index > SEGMENT_COUNT) {
                break; // Долетели до x = 4, сначала надо удалить точки
            }

            const double x = 4.0 * next_index / SEGMENT_COUNT;
            stack.push(Position{ x, -x * x + 4.0 * x }, next_index);
        }

        const int remove_count = removals(random);
        Position removed{};

        for (int i = 0; i < remove_count; ++i) {
            if (!stack.pop(removed)) {
                break;
            }
        }

        // Одна серия добавлений и удалений = одна новая опубликованная версия
        ++published_versions;
        std::this_thread::yield();
    }
}

void reader(LockFreeStack& stack, std::atomic<bool>& running, ReaderStats& stats) {
    while (running.load()) {
        LockFreeStack::ReaderGuard guard(stack);
        const auto* snapshot = stack.snapshot();

        ++stats.versions_read;
        if (!is_consistent(snapshot)) {
            ++stats.consistency_errors;
        }
    }
}

void sample_memory(MemoryStats& stats) {
    PROCESS_MEMORY_COUNTERS counters{};

    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters,
        static_cast<DWORD>(sizeof(counters)))) {
        return;
    }

    const std::size_t bytes = counters.WorkingSetSize;
    stats.total_bytes += bytes;
    ++stats.samples;

    if (bytes > stats.peak_bytes) {
        stats.peak_bytes = bytes;
    }
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    setlocale(LC_ALL, ".UTF-8");

    std::cout << "По ком звонит Колокольчик!\n";
    std::cout << "Продолжительность: " << TEST_DURATION.count() << " с\n";
    std::cout << "N = " << SEGMENT_COUNT << ", шаг = " << STEP
        << ", epsilon = " << EPSILON << ", seed = " << RANDOM_SEED << "\n";
    std::cout << "Читающих потоков: " << READER_COUNT << "\n";
    std::cout << "atomic<Node*> is_lock_free: "
        << (LockFreeStack().is_lock_free() ? "true" : "false") << "\n\n";

    LockFreeStack stack;
    std::atomic<bool> running{ true };
    std::uint64_t published_versions = 0;
    std::vector<ReaderStats> reader_stats(READER_COUNT);

    const auto start = std::chrono::steady_clock::now();
    std::thread writer_thread(writer, std::ref(stack), std::ref(running),
        std::ref(published_versions));

    std::vector<std::thread> readers;
    readers.reserve(READER_COUNT);

    for (std::size_t i = 0; i < READER_COUNT; ++i) {
        readers.emplace_back(reader, std::ref(stack), std::ref(running),
            std::ref(reader_stats[i]));
    }

    MemoryStats memory;
    while (std::chrono::steady_clock::now() - start < TEST_DURATION) {
        sample_memory(memory);
        std::this_thread::sleep_for(MEMORY_SAMPLE_INTERVAL);
    }

    running = false;
    writer_thread.join();

    for (auto& reader_thread : readers) {
        reader_thread.join();
    }

    sample_memory(memory);

    std::uint64_t total_reads = 0;
    std::uint64_t total_errors = 0;

    std::cout << "\nСоздано версий: " << published_versions << "\n";

    for (std::size_t i = 0; i < READER_COUNT; ++i) {
        std::cout << "Читатель " << i + 1 << ": прочитано версий "
            << reader_stats[i].versions_read << ", ошибок "
            << reader_stats[i].consistency_errors << "\n";
        total_reads += reader_stats[i].versions_read;
        total_errors += reader_stats[i].consistency_errors;
    }

    const double average_mb = memory.samples == 0 ? 0.0
        : static_cast<double>(memory.total_bytes / memory.samples) / (1024.0 * 1024.0);
    const double peak_mb = memory.peak_bytes / (1024.0 * 1024.0);

    std::cout << "Всего проверено снимков: " << total_reads << "\n";
    std::cout << "Ошибок консистентности: " << total_errors << "\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Средний рабочий набор: " << average_mb << " МиБ ("
        << memory.samples << " замеров)\n";
    std::cout << "Пиковый рабочий набор: " << peak_mb << " МиБ\n";

    system("pause");
    return 0;
}
