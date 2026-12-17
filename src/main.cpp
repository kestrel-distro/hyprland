#include "defines.hpp"
#include "helpers/MiscFunctions.hpp"
#include "debug/log/Logger.hpp"
#include "Compositor.hpp"
#include "config/ConfigManager.hpp"
#include "init/initHelpers.hpp"
#include "ipc/s1/S1.hpp"
#include "helpers/env/Env.hpp"
#include "kestrel/KestrelHint.hpp"
#include "render/Renderer.hpp"
#include "state/MonitorState.hpp"

#include <csignal>
#include <cstdio>
#include <chrono>
#include <thread>
#include <hyprutils/string/String.hpp>

#include <dlfcn.h>
#include <unistd.h>
#include <hyprutils/memory/Casts.hpp>
#include <print>
using namespace Hyprutils::String;
using namespace Hyprutils::Memory;

#include <fcntl.h>
#include <iterator>
#include <vector>
#include <stdexcept>
#include <string>
#include <string_view>
#include <span>
#include <filesystem>

static void help() {
    std::println("usage: Hyprland [arg [...]].\n");
    std::println(R"#(Arguments:
    --help              -h       - Show this message again
    --config FILE       -c FILE  - Specify config file to use
    --socket NAME                - Sets the Wayland socket name (for Wayland socket handover)
    --wayland-fd FD              - Sets the Wayland socket fd (for Wayland socket handover)
    --watchdog-fd FD             - Used by start-hyprland
    --safe-mode                  - Starts Hyprland in safe mode
    --systeminfo                 - Prints system infos
    --i-am-really-stupid         - Omits root user privileges check (why would you do that?)
    --verify-config              - Do not run Hyprland, only print if the config has any errors
    --version           -v       - Print this binary's version
    --version-json               - Print this binary's version as json
    --locked-cmd [COMMAND]       - Launches locker on startup via the provided command)#");
}

static void reapZombieChildrenAutomatically() {
    struct sigaction act;
    act.sa_handler = SIG_DFL;
    sigemptyset(&act.sa_mask);
    act.sa_flags = SA_NOCLDWAIT;
#ifdef SA_RESTORER
    act.sa_restorer = NULL;
#endif
    sigaction(SIGCHLD, &act, nullptr);
}

int main(int argc, char** argv) {

    // export HYPRLAND_CMD
    std::string cmd = argv[0];
    for (int i = 1; i < argc; ++i)
        cmd += std::string(" ") + argv[i];

    setenv("HYPRLAND_CMD", cmd.c_str(), 1);
    setenv("XDG_BACKEND", "wayland", 1);
    setenv("XDG_SESSION_TYPE", "wayland", 1);
    setenv("_JAVA_AWT_WM_NONREPARENTING", "1", 1);
    setenv("MOZ_ENABLE_WAYLAND", "1", 1);

    // parse some args
    std::string configPath;
    std::string socketName;
    std::string startLockedCommand;
    int         socketFd   = -1;
    bool        ignoreSudo = false, verifyConfig = false, safeMode = false, startLocked = false;
    int         watchdogFd = -1;

    if (argc > 1) {
        std::span<char*> args{argv + 1, sc<std::size_t>(argc - 1)};

        for (auto it = args.begin(); it != args.end(); it++) {
            std::string_view value = *it;

            if (value == "--i-am-really-stupid" && !ignoreSudo) {
                std::println("[ WARNING ] Running Hyprland with superuser privileges might damage your system");

                ignoreSudo = true;
            } else if (value == "--socket") {
                if (std::next(it) == args.end()) {
                    help();

                    return 1;
                }

                socketName = *std::next(it);
                it++;
            } else if (value == "--wayland-fd") {
                if (std::next(it) == args.end()) {
                    help();

                    return 1;
                }

                const auto FD_STR = *std::next(it);
                try {
                    socketFd = std::stoi(FD_STR);

                    // check if socketFd is a valid file descriptor
                    if (fcntl(socketFd, F_GETFD) == -1)
                        throw std::runtime_error("invalid or closed file descriptor");
                } catch (const std::exception& e) {
                    std::println(stderr, "[ ERROR ] (main.cpp:{}) | Invalid Wayland FD '{}': {}!", __LINE__, FD_STR, e.what());
                    help();

                    return 1;
                }

                it++;
            } else if (value == "-c" || value == "--config") {
                if (std::next(it) == args.end()) {
                    help();

                    return 1;
                }
                configPath = *std::next(it);

                try {
                    const auto ABS_PATH = std::filesystem::canonical(configPath);

                    if (!std::filesystem::is_regular_file(ABS_PATH)) {
                        throw std::runtime_error("not a regular file");
                    }
                    configPath = ABS_PATH;
                } catch (const std::exception& e) {
                    std::println(stderr, "[ ERROR ] (main.cpp:{}) | Config file '{}' is invalid: {}!", __LINE__, configPath, e.what());
                    help();

                    return 1;
                }

                LOG(Log::DEBUG, "User-specified config location: '{}'", configPath);

                it++;

                continue;
            } else if (value == "-h" || value == "--help") {
                help();

                return 0;
            } else if (value == "-v" || value == "--version") {
                std::println("{}", IPC::Socket1::version(IPC::Socket1::eOutputFormat::FORMAT_NORMAL));
                return 0;
            } else if (value == "--version-json") {
                std::println("{}", IPC::Socket1::version(IPC::Socket1::eOutputFormat::FORMAT_JSON));
                return 0;
            } else if (value == "--systeminfo") {
                std::println("{}", IPC::Socket1::systemInfo(IPC::Socket1::eOutputFormat::FORMAT_NORMAL));
                return 0;
            } else if (value == "--verify-config") {
                verifyConfig = true;
                continue;
            } else if (value == "--safe-mode") {
                safeMode = true;
                continue;
            } else if (value == "--watchdog-fd") {
                if (std::next(it) == args.end()) {
                    help();
                    return 1;
                }

                const auto WATCHDOG_STR = *std::next(it);
                try {
                    watchdogFd = std::stoi(WATCHDOG_STR);
                    it++;
                } catch (const std::exception& e) {
                    std::println(stderr, "[ ERROR ] (main.cpp:{}) | Invalid watchdog FD '{}': {}!", __LINE__, WATCHDOG_STR, e.what());
                    help();
                    return 1;
                }
            } else if (value == "--locked-cmd") {
                if (std::next(it) == args.end()) {
                    help();
                    return 1;
                }

                startLocked        = true;
                startLockedCommand = *std::next(it);
                it++;

                continue;
            } else if (value == "--locked") {
                startLocked = true;
                continue;
            } else {
                std::println(stderr, "[ ERROR ] Unknown option '{}' !", value);
                help();

                return 1;
            }
        }
    }

    if (auto env = getenv("XDG_RUNTIME_DIR"); !env || env[0] == '\0') {
        std::println(stderr, "[ ERROR ] XDG_RUNTIME_DIR is not set. Make sure you're running on a real, properly set up user.");
        return 1;
    }

    if (!ignoreSudo && NInit::isSudo()) {
        std::println(stderr,
                     "[ ERROR ] Hyprland was launched with superuser privileges, but the privileges check is not omitted.\n"
                     "          Hint: Use the --i-am-really-stupid flag to omit that check.");

        return 1;
    } else if (ignoreSudo && NInit::isSudo())
        std::println("Superuser privileges check is omitted. I hope you know what you're doing.");

    if (socketName.empty() ^ (socketFd == -1)) {
        std::println(stderr,
                     "[ ERROR ] Hyprland was launched with only one of --socket and --wayland-fd.\n"
                     "          Hint: Pass both --socket and --wayland-fd to perform Wayland socket handover.");

        return 1;
    }

    if (!verifyConfig) {
        std::println("Welcome to Hyprland!");
        std::println(R"#(

                     YY    UJ
                    YYY    UUJ
                   XXXY    UUUU
                  zXXXX    UUUUU
                zzzzX        UUUUJ
               cczzz          UUUUJ
             vccccz            UUUUUJ
            vvcccc              UUUUUJ
           vvvvv                  UUUUJ
          uuuvv                    UUUUJ
         uuuuu                      UUUUU
        nnnuu                        UUUUU
       nnnnn                          YUUUU
       xxnn                            YUUU
       xxxn                            YYUU
      xxxx                              YYUU
      rxxx                              YYYY
      rrrx                              YYYY
       rrrx                            XXXY
       rrrr                            XXXX
        rrrr                          zzXX
         rrrr                        zzzz
          rrrrr                    ccczz
           rrrrrx                vccccc
             rrrrxxxx        uuvvvvvc
                rrxxxxxxnnnnuuuuuv
                    xxxxxnnnnu


)#");
    }
#if defined(__linux__)
    NInit::lowerAmbientCaps();
#endif
    // let's init the compositor.
    // it initializes basic Wayland stuff in the constructor.
    try {
        Core::compositor()                       = makeUnique<Core::CCompositor>(verifyConfig);
        Core::compositor()->m_explicitConfigPath = configPath;
    } catch (const std::exception& e) {
        std::println(stderr, "Hyprland threw in ctor: {}\nCannot continue.", e.what());
        return 1;
    }

    reapZombieChildrenAutomatically();

    bool watchdogOk = watchdogFd > 0;

    if (watchdogFd > 0)
        watchdogOk = Core::compositor()->setWatchdogFd(watchdogFd);
    if (safeMode)
        Core::compositor()->m_safeMode = true;

    if (startLocked) {
        Core::compositor()->m_startLocked        = true;
        Core::compositor()->m_startLockedCommand = startLockedCommand;
    }

    if (!watchdogOk && !verifyConfig)
        LOG(Log::WARN, "WARNING: Hyprland is being launched without start-hyprland. This is highly advised against.");

    Core::compositor()->initServer(socketName, socketFd);

    // Tell scx_kestrel this is the compositor (hint 1). A no-op on a stock
    // kernel. Re-applied once after startup so threads created during
    // compositor init are covered too.
    KestrelHint::setProcess(1);
    // Threads created after this point - aquamarine's DRM event thread, the
    // PipeWire and portal threads - do not inherit a per-task hint, so the
    // whole process is re-hinted on a slow cadence. That is the dependency
    // bridge: the libraries' threads land in the desktop class without any of
    // those libraries knowing about Kestrel.
    std::thread([] {
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            KestrelHint::setProcess(1);
            std::this_thread::sleep_for(std::chrono::seconds(28));
        }
    }).detach();

    if (verifyConfig) {
        const auto verify = Config::mgr()->configVerifPassed();
        Config::mgr().reset();
        return !verify;
    }

    LOG(Log::DEBUG, "Hyprland init finished.");

    // If all's good to go, start.
    // Kestrel: page the compositor's own cold heap out while the session is
    // idle. process_madvise across processes is refused under yama scope 1 and
    // a daemon would need CAP_SYS_NICE, so the compositor reclaims itself.
    //
    // Idle here means either every monitor is DPMS-off, or the scene is static:
    // a desktop clock damages once a minute, so a handful of frames per poll is
    // still "nothing is animating". Anything faster resets the window.
    std::thread([] {
        constexpr int  POLL_SECONDS  = 10;
        constexpr int  IDLE_SECONDS  = 120;
        constexpr int  COOLOFF       = 300;
        constexpr int  FRAMES_PER_POLL_IDLE = 2;
        // The library is not a link-time dependency of the compositor: resolve
        // it from the process if something already loaded it, otherwise open it
        // by name. A system without libkestrel-hint simply keeps the old
        // behaviour.
        auto resolve = [](const char* name) -> void* {
            void* sym = dlsym(RTLD_DEFAULT, name);
            if (sym)
                return sym;
            static void* handle = dlopen("libkestrel-hint.so.1", RTLD_LAZY | RTLD_LOCAL);
            if (!handle)
                handle = dlopen("libkestrel-hint.so", RTLD_LAZY | RTLD_LOCAL);
            return handle ? dlsym(handle, name) : nullptr;
        };
        auto           reclaimSelf   = reinterpret_cast<long (*)(void)>(resolve("kestrel_reclaim_self"));
        auto           trimHeap      = reinterpret_cast<int (*)(void)>(resolve("kestrel_trim"));
        if (!reclaimSelf)
            return;

        uint64_t lastFrames   = 0;
        int      idleFor      = 0;
        int      sinceReclaim = COOLOFF;

        auto allDisplaysOff = [] {
            if (!Core::compositor())
                return false;
            bool any = false;
            for (const auto& monitor : State::monitorState()->monitors()) {
                if (!monitor)
                    continue;
                any = true;
                if (monitor->m_dpmsStatus)
                    return false;
            }
            return any;
        };

        // The shell decides when the session is dark; it asks for a pass by
        // touching this file. That keeps the trigger in the component that
        // knows (Presence), instead of guessing from frame timing here.
        const char* requestPath = std::getenv("XDG_RUNTIME_DIR");
        std::string requestFile = requestPath ? std::string(requestPath) + "/kestrel/reclaim-request" : "";

        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(POLL_SECONDS));
            if (!requestFile.empty() && access(requestFile.c_str(), F_OK) == 0) {
                unlink(requestFile.c_str());
                const long paged = reclaimSelf();
                if (trimHeap)
                    trimHeap();
                LOG(Log::DEBUG, "Kestrel: reclaim on request paged out {} MB", paged / (1024 * 1024));
                sinceReclaim = 0;
                idleFor      = 0;
                continue;
            }

            const bool displaysOff = allDisplaysOff();

            uint64_t frames = lastFrames;
            if (Render::renderer())
                frames = Render::renderer()->m_kestrelFrameCounter.load(std::memory_order_relaxed);

            const uint64_t delta = frames - lastFrames;
            lastFrames           = frames;

            if (delta > FRAMES_PER_POLL_IDLE && !displaysOff)
                idleFor = 0;
            else
                idleFor += POLL_SECONDS;

            sinceReclaim += POLL_SECONDS;

            if (idleFor < IDLE_SECONDS || sinceReclaim < COOLOFF)
                continue;

            const long paged = reclaimSelf();
            if (trimHeap)
                trimHeap();
            LOG(Log::DEBUG, "Kestrel: idle reclaim paged out {} MB", paged / (1024 * 1024));
            sinceReclaim = 0;
            idleFor      = 0;
        }
    }).detach();

    Core::compositor()->startCompositor();

    Core::compositor()->cleanup();

    Core::compositor().reset();

    LOG(Log::DEBUG, "Hyprland has reached the end.");

    return EXIT_SUCCESS;
}
