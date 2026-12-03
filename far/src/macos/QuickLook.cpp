/*
QuickLook.cpp

macOS Quick Look integration, see QuickLook.hpp
*/

#ifdef __APPLE__

#include "headers.hpp"

#include "QuickLook.hpp"
#include "dirmix.hpp"

#include <spawn.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <thread>

extern char **environ;

namespace QuickLook
{
	static pid_t s_pid = 0;
	static int s_fd = -1;
	static std::string s_last_path;

	// Closes pipe (helper exits on EOF) and reaps helper in background to avoid zombie
	static void Reap()
	{
		if (s_fd != -1) {
			close(s_fd);
			s_fd = -1;
		}
		if (s_pid > 0) {
			pid_t pid = s_pid;
			std::thread([pid]() {
				int status;
				waitpid(pid, &status, 0);
			}).detach();
			s_pid = 0;
		}
		s_last_path.clear();
	}

	// Returns false and cleans up if helper went away (e.g. user closed its window)
	static bool CheckAlive()
	{
		if (s_pid <= 0)
			return false;

		int status;
		if (waitpid(s_pid, &status, WNOHANG) == s_pid) {
			s_pid = 0; // already reaped
			Reap();
			return false;
		}
		return true;
	}

	static bool Send(const std::string &path)
	{
		std::string line = path;
		line+= '\n';
		const char *p = line.data();
		size_t left = line.size();
		while (left) {
			ssize_t r = write(s_fd, p, left);
			if (r < 0) {
				if (errno == EINTR)
					continue;
				Reap(); // EPIPE - helper exited
				return false;
			}
			p+= r;
			left-= (size_t)r;
		}
		s_last_path = path;
		return true;
	}

	static bool Start()
	{
		const std::string &helper = GetHelperPathName("far2m_quicklook");

		int fds[2];
		if (pipe(fds) == -1)
			return false;

		fcntl(fds[1], F_SETFD, FD_CLOEXEC);

		posix_spawn_file_actions_t fa;
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fds[0], STDIN_FILENO);
		posix_spawn_file_actions_addclose(&fa, fds[0]);
		posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

		posix_spawnattr_t attr;
		posix_spawnattr_init(&attr);
		// Own process group, so terminal's Ctrl+C etc don't reach helper
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_CLOEXEC_DEFAULT);
		posix_spawnattr_setpgroup(&attr, 0);

		char *argv[] = {(char *)helper.c_str(), nullptr};
		pid_t pid = 0;
		int r = posix_spawn(&pid, helper.c_str(), &fa, &attr, argv, environ);

		posix_spawnattr_destroy(&attr);
		posix_spawn_file_actions_destroy(&fa);
		close(fds[0]);

		if (r != 0) {
			fprintf(stderr, "QuickLook: failed to start '%s': %d\n", helper.c_str(), r);
			close(fds[1]);
			return false;
		}

		s_pid = pid;
		s_fd = fds[1];
		s_last_path.clear();
		return true;
	}

	bool IsActive()
	{
		return CheckAlive();
	}

	void Close()
	{
		Reap();
	}

	void Toggle(const std::string &path)
	{
		if (CheckAlive()) {
			Close();
			return;
		}
		if (path.empty())
			return;
		if (Start())
			Send(path);
	}

	void Follow(const std::string &path)
	{
		if (path.empty() || path == s_last_path)
			return;
		if (CheckAlive())
			Send(path);
	}
}

#endif
