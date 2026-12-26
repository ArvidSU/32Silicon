// stdlib: libc++
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <typeinfo>
#include <unordered_map>
#include <vector>

struct Base {
    virtual ~Base() {}
    virtual int value() const { return 1; }
};
struct Other {
    virtual ~Other() {}
};
struct Derived : Base, Other {
    int value() const override { return 2; }
};
struct Trouble : std::runtime_error {
    explicit Trouble(const std::string &what) : std::runtime_error("trouble: " + what) {}
};

static int destroyed;
struct PerThread {
    int count = 0;
    ~PerThread() { ++destroyed; }
};
static thread_local PerThread per_thread;

static int fail(int depth)
{
    std::string held(100, 'x');
    if (!depth) throw Trouble("bottom");
    return fail(depth - 1) + (int)held.size();
}

static void containers()
{
    std::vector<std::string> words{"pear", "apple", "a word that is longer than the short string buffer", "fig"};
    std::sort(words.begin(), words.end());
    std::map<std::string, size_t> lengths;
    for (auto &w : words) lengths[w] = w.size();
    for (auto &p : lengths) std::cout << p.first << '=' << p.second << ' ';
    std::cout << std::endl;
    std::unordered_map<int, std::shared_ptr<Base>> objects;
    for (int k = 0; k < 100; ++k) objects[k] = k % 3 ? std::make_shared<Base>() : std::make_shared<Derived>();
    int sum = 0;
    for (auto &p : objects) sum += p.second->value();
    std::cout << "sum " << sum << " cast " << (dynamic_cast<Other *>(objects[3].get()) != nullptr)
              << (dynamic_cast<Other *>(objects[4].get()) != nullptr) << " " << typeid(*objects[3]).name() << "\n";
    std::string text = "0123456789";
    text.insert(5, "abc").replace(0, 2, "zz").append(20, '!');
    std::cout << text << " " << text.find("abc") << " " << std::to_string(-42) << " " << std::stoi("77") << " " << std::stod("2.5") << "\n";
}

static void streams()
{
    std::ostringstream out;
    out << std::hex << std::showbase << 255 << std::dec << ' ' << std::setprecision(4) << std::fixed << 3.14159265 << ' '
        << std::setw(8) << std::setfill('*') << 42 << ' ' << std::boolalpha << true;
    std::cout << out.str() << "\n";
    std::istringstream in("12 3.5 word\nrest of line");
    int i;
    double d;
    std::string w, line;
    in >> i >> d >> w;
    std::getline(in, line);
    std::getline(in, line);
    std::cout << i << ' ' << d << ' ' << w << " [" << line << "] " << in.eof() << "\n";
    std::wstring wide = L"wide";
    std::wostringstream wout;
    wout << wide << 7;
    std::cout << wout.str().size() << "\n";
}

static void exceptions()
{
    try {
        fail(5);
    } catch (const std::exception &e) {
        std::cout << e.what() << "\n";
    }
    std::exception_ptr kept;
    try {
        std::vector<int>().at(3);
    } catch (...) {
        kept = std::current_exception();
    }
    try {
        std::rethrow_exception(kept);
    } catch (const std::out_of_range &e) {
        std::cout << "again: " << e.what() << "\n";
    }
    try {
        try {
            throw 5;
        } catch (int n) {
            throw std::string("from ") + std::to_string(n);
        }
    } catch (const std::string &s) {
        std::cout << s << " " << std::uncaught_exception() << "\n";
    }
    try {
        std::function<int()> empty;
        empty();
    } catch (const std::bad_function_call &) {
        std::cout << "bad call\n";
    }
}

static void threads()
{
    std::mutex lock;
    std::condition_variable changed;
    int turn = 0, total = 0;
    std::vector<std::thread> all;
    for (int k = 0; k < 4; ++k)
        all.emplace_back([&, k] {
            per_thread.count = k;
            std::unique_lock<std::mutex> held(lock);
            changed.wait(held, [&] { return turn == k; });
            total = total * 10 + per_thread.count;
            ++turn;
            changed.notify_all();
        });
    for (auto &t : all) t.join();
    std::cout << "order " << total << " destroyed " << destroyed << "\n";
    auto answer = std::async(std::launch::async, [] { return 6 * 7; });
    auto broken = std::async(std::launch::async, []() -> int { throw Trouble("async"); });
    std::cout << answer.get() << "\n";
    try {
        broken.get();
    } catch (const Trouble &t) {
        std::cout << t.what() << "\n";
    }
    std::once_flag once;
    int calls = 0;
    for (int k = 0; k < 3; ++k) std::call_once(once, [&] { ++calls; });
    auto start = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << calls << " slept " << (took >= 20 && took < 2000) << "\n";
}

int main()
{
    std::cout << "libc++\n";
    containers();
    streams();
    exceptions();
    threads();
    std::regex pair("(\\w+)=(\\d+)");
    std::smatch m;
    std::string text = "width=640 height=480";
    for (; std::regex_search(text, m, pair); text = m.suffix()) std::cout << m[1] << ":" << m[2] << " ";
    std::mt19937 random(1);
    std::cout << random() << " " << std::uniform_int_distribution<int>(0, 0)(random) << std::endl;
    std::shared_ptr<int> shared = std::make_shared<int>(3);
    std::weak_ptr<int> watch = shared;
    std::cout << shared.use_count() << " " << watch.expired();
    shared.reset();
    std::cout << " " << watch.expired() << "\n";
    return 0;
}
