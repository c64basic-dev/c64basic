#include <runtime.h> // IWYU pragma: keep


// Linked with every object of the runtime library and nothing else, so the
// build fails if the runtime depends on another module
int main(void)
{
    return 0;
}
