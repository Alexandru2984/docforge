#include "worker/exec.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <thread>

namespace df {
namespace {

struct Buffer
{
    std::string data;
    size_t limit{65536};

    void append(const char *bytes, size_t n)
    {
        data.append(bytes, n);
        if (data.size() > limit * 2)
            data.erase(0, data.size() - limit);
    }
};

bool set_limit(int resource, rlim_t soft, rlim_t hard)
{
    struct rlimit limit{soft, hard};
    return ::setrlimit(resource, &limit) == 0;
}

int prepare_stdin(const std::string &data)
{
    if (data.empty())
        return ::open("/dev/null", O_RDONLY | O_CLOEXEC);

    int fd = ::memfd_create("docforge-input", MFD_CLOEXEC);
    if (fd < 0)
        return -1;
    size_t written = 0;
    while (written < data.size())
    {
        ssize_t n = ::write(fd, data.data() + written, data.size() - written);
        if (n > 0)
            written += static_cast<size_t>(n);
        else if (n == 0 || errno != EINTR)
            break;
    }
    if (written == data.size() && ::lseek(fd, 0, SEEK_SET) == 0)
        return fd;
    ::close(fd);
    return -1;
}

}  // namespace

RunResult run_process(const std::vector<std::string> &argv,
                      const RunOptions &options)
{
    RunResult result;
    if (argv.empty())
    {
        result.spawn_failed = true;
        return result;
    }

    // Prepare allocations and path resolution before forking a threaded worker.
    std::string executable = argv.front();
    if (executable.find('/') == std::string::npos)
    {
        executable.clear();
        for (const char *directory : {"/usr/local/bin/", "/usr/bin/", "/bin/"})
        {
            std::string candidate = directory + argv.front();
            if (::access(candidate.c_str(), X_OK) == 0)
            {
                executable = std::move(candidate);
                break;
            }
        }
    }
    if (executable.empty())
    {
        result.spawn_failed = true;
        return result;
    }

    std::vector<std::string> env_storage{
        "PATH=/usr/local/bin:/usr/bin:/bin", "LANG=C.UTF-8", "LC_ALL=C.UTF-8",
        "HOME=" + options.working_dir, "TMPDIR=" + options.working_dir + "/tmp",
        "PYTHONDONTWRITEBYTECODE=1", "PYTHONIOENCODING=utf-8", "SOURCE_DATE_EPOCH=0"};
    for (const auto &[key, value] : options.environment)
        env_storage.push_back(key + "=" + value);
    std::vector<char *> envp;
    for (auto &item : env_storage)
        envp.push_back(item.data());
    envp.push_back(nullptr);
    std::vector<char *> args;
    for (const auto &item : argv)
        args.push_back(const_cast<char *>(item.c_str()));
    args.push_back(nullptr);

    int input = prepare_stdin(options.stdin_data);
    if (input < 0)
    {
        result.spawn_failed = true;
        return result;
    }
    int out_pipe[2];
    int err_pipe[2];
    if (::pipe2(out_pipe, O_CLOEXEC) != 0)
    {
        ::close(input);
        result.spawn_failed = true;
        return result;
    }
    if (::pipe2(err_pipe, O_CLOEXEC) != 0)
    {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(input);
        result.spawn_failed = true;
        return result;
    }

    pid_t pid = ::fork();
    if (pid < 0)
    {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        ::close(input);
        result.spawn_failed = true;
        return result;
    }
    if (pid == 0)
    {
        if (::setsid() < 0 || ::dup2(out_pipe[1], STDOUT_FILENO) < 0 ||
            ::dup2(err_pipe[1], STDERR_FILENO) < 0 || ::dup2(input, STDIN_FILENO) < 0)
            _exit(126);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        ::close(input);
        ::umask(077);
        // Java-based validators reserve a large virtual address space; the
        // worker cgroup still bounds physical memory.
        if (!set_limit(RLIMIT_AS, 3ULL * 1024 * 1024 * 1024, 3ULL * 1024 * 1024 * 1024) ||
            !set_limit(RLIMIT_CPU, options.timeout_seconds + 10, options.timeout_seconds + 20) ||
            !set_limit(RLIMIT_FSIZE, 1024ULL * 1024 * 1024, 1024ULL * 1024 * 1024) ||
            !set_limit(RLIMIT_NOFILE, 512, 512))
            _exit(126);
        if (!options.working_dir.empty() && ::chdir(options.working_dir.c_str()) != 0)
            _exit(126);

        ::execve(executable.c_str(), args.data(), envp.data());
        _exit(127);
    }

    ::close(out_pipe[1]);
    ::close(err_pipe[1]);
    ::close(input);
    ::fcntl(out_pipe[0], F_SETFL, O_NONBLOCK);
    ::fcntl(err_pipe[0], F_SETFL, O_NONBLOCK);

    Buffer out_buffer{ "", options.max_output_bytes };
    Buffer err_buffer{ "", options.max_output_bytes };
    bool stdout_open = true;
    bool stderr_open = true;
    bool finished = false;
    int status = -1;
    std::exception_ptr cancel_error;
    auto started = std::chrono::steady_clock::now();
    auto deadline = started + std::chrono::seconds(std::max(1, options.timeout_seconds));
    auto last_cancel_check = started;
    std::chrono::steady_clock::time_point exited_at{};

    auto drain = [&](int fd, Buffer &buffer, bool &open) {
        char chunk[8192];
        for (int reads = 0; reads < 8; ++reads)
        {
            ssize_t n = ::read(fd, chunk, sizeof(chunk));
            if (n > 0)
            {
                buffer.append(chunk, static_cast<size_t>(n));
                continue;
            }
            if (n == 0)
            {
                ::close(fd);
                open = false;
            }
            else if (errno != EAGAIN && errno != EINTR)
            {
                ::close(fd);
                open = false;
            }
            break;
        }
    };

    for (;;)
    {
        if (!finished)
        {
            pid_t wait_result = ::waitpid(pid, &status, WNOHANG);
            if (wait_result == pid || (wait_result < 0 && errno != EINTR))
            {
                finished = true;
                exited_at = std::chrono::steady_clock::now();
            }
        }
        if (!finished)
        {
            auto now = std::chrono::steady_clock::now();
            if (now >= deadline)
            {
                result.timed_out = true;
                ::kill(-pid, SIGKILL);
                ::kill(pid, SIGKILL);
                break;
            }
            if (options.cancel && now - last_cancel_check > std::chrono::milliseconds(500))
            {
                last_cancel_check = now;
                try
                {
                    result.canceled = options.cancel();
                }
                catch (...)
                {
                    cancel_error = std::current_exception();
                }
                if (result.canceled || cancel_error)
                {
                    ::kill(-pid, SIGKILL);
                    ::kill(pid, SIGKILL);
                    break;
                }
            }
        }

        struct pollfd fds[2];
        int count = 0;
        if (stdout_open)
        {
            fds[count].fd = out_pipe[0];
            fds[count].events = POLLIN;
            fds[count].revents = 0;
            ++count;
        }
        if (stderr_open)
        {
            fds[count].fd = err_pipe[0];
            fds[count].events = POLLIN;
            fds[count].revents = 0;
            ++count;
        }
        if (finished && count == 0)
            break;
        ::poll(fds, static_cast<nfds_t>(count), 100);
        if (stdout_open)
            drain(out_pipe[0], out_buffer, stdout_open);
        if (stderr_open)
            drain(err_pipe[0], err_buffer, stderr_open);
        if (finished && !stdout_open && !stderr_open)
            break;
        if (finished)
        {
            if (std::chrono::steady_clock::now() - exited_at >
                std::chrono::seconds(2))
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    if (!finished)
    {
        int kill_status = 0;
        for (int i = 0; i < 50; ++i)
        {
            if (::waitpid(pid, &kill_status, WNOHANG) == pid)
            {
                status = kill_status;
                finished = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (!finished)
            while (::waitpid(pid, &status, 0) < 0 && errno == EINTR)
            {
            }
    }
    if (stdout_open)
        drain(out_pipe[0], out_buffer, stdout_open);
    if (stderr_open)
        drain(err_pipe[0], err_buffer, stderr_open);
    if (stdout_open)
        ::close(out_pipe[0]);
    if (stderr_open)
        ::close(err_pipe[0]);
    if (cancel_error)
        std::rethrow_exception(cancel_error);

    result.out = out_buffer.data;
    result.err = err_buffer.data;
    if (result.timed_out || result.canceled)
        result.exit_code = -1;
    else if (WIFEXITED(status))
        result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        result.exit_code = 128 + WTERMSIG(status);
    else
        result.exit_code = -1;
    return result;
}

}  // namespace df
