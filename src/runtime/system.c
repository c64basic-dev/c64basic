#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/system.h>
#include <runtime/util.h>
#include <stdlib.h>

#ifndef _WIN32
    #include <sys/wait.h>
#endif


RT_STATIC int system_run(const char* command)
{
    int status = system(command);
#ifdef _WIN32
    // The exit code of cmd.exe, which is that of the command
    return status < 0 || status > 255 ? 255 : status;
#else
    if (status == -1 || !WIFEXITED(status)) {
        return 255;
    }
    return WEXITSTATUS(status);
#endif
}


RT_STATIC const char* system_env(const char* name)
{
    return getenv(name);
}
