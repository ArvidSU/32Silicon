#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <vector>

struct Base {
    virtual ~Base() {}
    virtual const char *name() const { return "base"; }
};

struct Derived : Base {
    const char *name() const { return "derived"; }
};

struct Tracer {
    Tracer() { std::printf("static constructor ran\n"); }
    ~Tracer() { std::printf("static destructor ran\n"); }
};

static Tracer tracer;
static std::string global_string("global std::string constructed");

struct Guard {
    const char *label;
    explicit Guard(const char *l) : label(l) {}
    ~Guard() { std::cout << "unwound " << label << std::endl; }
};

static int thrower(int depth)
{
    Guard guard(depth == 2 ? "frame 2" : "frame");
    if (depth == 0) throw std::runtime_error("deep error");
    return thrower(depth - 1) + 1;
}

int main()
{
    std::cout << "iostream " << 42 << ' ' << 3.25 << std::endl;
    std::string s = "hello";
    s += ", ";
    s.append("world");
    std::cout << s << " (" << s.size() << " chars)" << std::endl;
    std::vector<int> v;
    for (int i = 0; i < 10; ++i) v.push_back(i * i);
    int sum = 0;
    for (size_t i = 0; i < v.size(); ++i) sum += v[i];
    std::cout << "vector sum " << sum << std::endl;
    std::map<std::string, int> m;
    m["one"] = 1;
    m["two"] = 2;
    m["three"] = 3;
    for (std::map<std::string, int>::iterator it = m.begin(); it != m.end(); ++it)
        std::cout << it->first << "=" << it->second << std::endl;
    try {
        thrower(3);
    } catch (const std::exception &e) {
        std::cout << "caught: " << e.what() << std::endl;
    }
    try {
        throw 7;
    } catch (int x) {
        std::cout << "caught int " << x << std::endl;
    }
    Base *b = new Derived;
    std::cout << "virtual " << b->name() << ", dynamic_cast " << (dynamic_cast<Derived *>(b) != 0)
              << ", typeid " << typeid(*b).name() << std::endl;
    delete b;
    std::ostringstream os;
    os << "formatted " << 1.5 << " " << std::hex << 255 << " " << std::dec << -12;
    std::cout << os.str() << std::endl;
    std::istringstream is("17 2.5 word");
    int n;
    double d;
    std::string w;
    is >> n >> d >> w;
    std::cout << "parsed " << n << " " << d << " " << w << std::endl;
    std::cout << global_string << std::endl;
    try {
        std::vector<int> empty;
        (void)empty.at(5);
    } catch (std::out_of_range &) {
        std::cout << "out_of_range from inside libstdc++ caught" << std::endl;
    }
    return 0;
}
