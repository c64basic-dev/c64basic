// Strings: build, reverse and count, as strings.bas, written by hand in
// C++ with std::string, as C has no string to compare with. substr() is
// MID$, LEFT$ and RIGHT$, which each make a new string, as in BASIC
#include <iostream>
#include <string>

int main()
{
    const int r = 500000;
    int count = 0;
    for (int t = 1; t <= r; ++t) {
        std::string s;
        for (int i = 1; i <= 20; ++i) {
            s += static_cast<char>(65 + i * t % 26);
        }
        std::string v;
        for (int i = static_cast<int>(s.size()); i >= 1; --i) {
            v += s.substr(i - 1, 1);
        }
        if (v.substr(0, 1) == s.substr(s.size() - 1, 1)) {
            ++count;
        }
    }
    std::cout << ' ' << count << '\n';
    return 0;
}
