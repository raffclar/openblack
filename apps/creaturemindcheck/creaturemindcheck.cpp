/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The second check of a creature mind file for the online service. The service sends one file on the standard input.
// The program reads it with openblack's own reader and writes a verdict as one line of JSON on the standard output.
// On Linux the program closes itself in a sandbox before it reads one byte of the file:
// - it has a memory limit and a processor time limit, and it can write no file;
// - it closes each open file other than the standard input, output and error;
// - a system call filter stops the program at the first call other than read, write, memory calls and exit.
// Thus the program cannot open a file, open a network connection or start a program.

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <MindCheck.h>

#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
#define OPENBLACK_MIND_CHECK_SANDBOX 1
#include <cerrno>
#include <cstddef>

#include <array>

#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#else
#define OPENBLACK_MIND_CHECK_SANDBOX 0
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif
#endif

using namespace openblack::creaturemind;

namespace
{
constexpr uint64_t k_DefaultMemoryMiB = 256;
constexpr uint64_t k_DefaultCpuSeconds = 2;

struct Options
{
	uint64_t memoryMiB {k_DefaultMemoryMiB};
	uint64_t cpuSeconds {k_DefaultCpuSeconds};
};

std::optional<uint64_t> ParseCount(std::string_view text)
{
	uint64_t value = 0;
	const auto* end = text.data() + text.size();
	const auto [at, error] = std::from_chars(text.data(), end, value);
	if (error != std::errc() || at != end || value == 0)
	{
		return std::nullopt;
	}
	return value;
}

std::optional<Options> ParseOptions(std::span<char*> args)
{
	Options options;
	for (size_t i = 0; i < args.size(); ++i)
	{
		const std::string_view arg = args[i];
		if (i + 1 >= args.size())
		{
			return std::nullopt;
		}
		const auto value = ParseCount(args[i + 1]);
		if (!value.has_value())
		{
			return std::nullopt;
		}
		if (arg == "--memory-mib")
		{
			options.memoryMiB = *value;
		}
		else if (arg == "--cpu-seconds")
		{
			options.cpuSeconds = *value;
		}
		else
		{
			return std::nullopt;
		}
		++i;
	}
	return options;
}

#if OPENBLACK_MIND_CHECK_SANDBOX

#if defined(__x86_64__)
constexpr uint32_t k_AuditArch = AUDIT_ARCH_X86_64;
#else
constexpr uint32_t k_AuditArch = AUDIT_ARCH_AARCH64;
#endif

constexpr sock_filter Statement(uint16_t code, uint32_t value)
{
	return {.code = code, .jt = 0, .jf = 0, .k = value};
}

constexpr sock_filter Jump(uint16_t code, uint32_t value, uint8_t ifTrue, uint8_t ifFalse)
{
	return {.code = code, .jt = ifTrue, .jf = ifFalse, .k = value};
}

/// The system calls that the program may make after it closes itself in the sandbox: read the standard input, write
/// the standard output and error, get and give back memory, and stop. The C library's abort also sends a signal to the
/// program itself.
constexpr std::array k_AllowedCalls = {
    SYS_read,   SYS_write,   SYS_exit,         SYS_exit_group,     SYS_brk,    SYS_mmap,   SYS_munmap,
    SYS_mremap, SYS_madvise, SYS_rt_sigreturn, SYS_rt_sigprocmask, SYS_getpid, SYS_gettid, SYS_tgkill,
};

bool SetLimit(int resource, uint64_t value)
{
	const rlimit limit {.rlim_cur = value, .rlim_max = value};
	return setrlimit(resource, &limit) == 0;
}

bool EnterSandbox(const Options& options)
{
	constexpr uint64_t k_MiB = 1024 * 1024;
	if (!SetLimit(RLIMIT_AS, options.memoryMiB * k_MiB) || !SetLimit(RLIMIT_CPU, options.cpuSeconds) ||
	    !SetLimit(RLIMIT_FSIZE, 0) || !SetLimit(RLIMIT_CORE, 0) || !SetLimit(RLIMIT_NOFILE, 3))
	{
		return false;
	}
#if defined(SYS_close_range)
	// An older kernel does not know the call. The filter below stops each other open in all cases.
	if (syscall(SYS_close_range, 3U, ~0U, 0U) != 0 && errno != ENOSYS)
	{
		return false;
	}
#endif
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0)
	{
		return false;
	}

	// The filter first stops a call of an other architecture. Then each allowed call jumps to the last instruction but
	// one, which allows it. A call that no instruction allows gets to the last instruction, which stops the program.
	constexpr size_t k_Head = 4;
	constexpr size_t k_Count = k_AllowedCalls.size();
	std::array<sock_filter, k_Head + k_Count + 2> program {};
	program[0] = Statement(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch));
	program[1] = Jump(BPF_JMP | BPF_JEQ | BPF_K, k_AuditArch, 1, 0);
	program[2] = Statement(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
	program[3] = Statement(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr));
	for (size_t i = 0; i < k_Count; ++i)
	{
		const auto toAllow = static_cast<uint8_t>(k_Count - i);
		program[k_Head + i] = Jump(BPF_JMP | BPF_JEQ | BPF_K, static_cast<uint32_t>(k_AllowedCalls[i]), toAllow, 0);
	}
	program[k_Head + k_Count] = Statement(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
	program[k_Head + k_Count + 1] = Statement(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
	const sock_fprog filter {.len = static_cast<unsigned short>(program.size()), .filter = program.data()};
	return prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &filter, 0, 0) == 0;
}

std::optional<std::vector<uint8_t>> ReadInput()
{
	std::vector<uint8_t> bytes(k_MaxCheckBytes + 1);
	size_t size = 0;
	while (size < bytes.size())
	{
		const auto got = ::read(STDIN_FILENO, bytes.data() + size, bytes.size() - size);
		if (got < 0 && errno == EINTR)
		{
			continue;
		}
		if (got < 0)
		{
			return std::nullopt;
		}
		if (got == 0)
		{
			break;
		}
		size += static_cast<size_t>(got);
	}
	bytes.resize(size);
	return bytes;
}

bool WriteOutput(std::string_view text)
{
	while (!text.empty())
	{
		const auto put = ::write(STDOUT_FILENO, text.data(), text.size());
		if (put < 0 && errno == EINTR)
		{
			continue;
		}
		if (put <= 0)
		{
			return false;
		}
		text.remove_prefix(static_cast<size_t>(put));
	}
	return true;
}

#else

bool EnterSandbox(const Options& /*options*/)
{
	return true;
}

std::optional<std::vector<uint8_t>> ReadInput()
{
#if defined(_WIN32)
	if (_setmode(_fileno(stdin), _O_BINARY) == -1)
	{
		return std::nullopt;
	}
#endif
	std::vector<uint8_t> bytes(k_MaxCheckBytes + 1);
	const auto size = std::fread(bytes.data(), 1, bytes.size(), stdin);
	if (std::ferror(stdin) != 0)
	{
		return std::nullopt;
	}
	bytes.resize(size);
	return bytes;
}

bool WriteOutput(std::string_view text)
{
	return std::fwrite(text.data(), 1, text.size(), stdout) == text.size() && std::fflush(stdout) == 0;
}

#endif
} // namespace

int main(int argc, char* argv[]) noexcept
{
	const auto options = ParseOptions(std::span(argv + 1, static_cast<size_t>(argc - 1)));
	if (!options.has_value())
	{
		std::fputs("usage: creaturemindcheck [--memory-mib N] [--cpu-seconds N] < FILE\n"
		           "Reads one creature mind file on the standard input and writes a verdict as JSON.\n",
		           stderr);
		return 1;
	}
	if (!EnterSandbox(*options))
	{
		std::fputs("creaturemindcheck: the sandbox could not start\n", stderr);
		return 2;
	}
	const auto bytes = ReadInput();
	if (!bytes.has_value())
	{
		return 3;
	}
	const auto verdict = CheckMind(*bytes);
	return WriteOutput(VerdictToJson(verdict, OPENBLACK_MIND_CHECK_SANDBOX != 0)) ? 0 : 3;
}
