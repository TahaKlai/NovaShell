# Project status

NovaShell implements the five learning milestones as a C17 teaching shell on Linux. See [the grammar and limits](README.md#language) and [learning guide](LEARNING_GUIDE.md).

| Milestone | Verified behavior |
| --- | --- |
| Loop and processes | Ubuntu WSL2 tests passed for EOF, quotes, exit codes, parent cd and recovery after failed exec |
| Pipelines | A 200,000-line stream, early reader exit, 33 stages, repeated fd counts, redirect restoration and a forced second-pipe failure passed |
| Environment and logic | Argument boundaries, environment inheritance, conditional side effects and last-stage status passed |
| Job control | PTY tests passed for stop, resume, foreground interrupt, idle reaping and background terminal input. Manual Ubuntu Ctrl+Z, bg, fg and Ctrl+C passed |
| Interface and memory | Help, status prompt, private opt-in history and quiet option implemented. GCC ASan and UBSan tests passed. A Valgrind sample reported zero errors and no remaining parent allocations |

A clean clone of implementation commit `1f38c6b` passed strict GCC and both Python suites on Ubuntu 24.04 x86-64. [GitHub Actions](https://github.com/TahaKlai/NovaShell/actions/runs/52125809799) passed strict GCC, strict Clang and sanitized GCC for that commit. Check the [workflow history](https://github.com/TahaKlai/NovaShell/actions) for later documentation and release commits.

Next steps include richer syntax diagnostics, more terminal-mode regression tests and a decision on licensing. No license has been selected.
