# NovaShell

[![Linux](https://github.com/TahaKlai/NovaShell/actions/workflows/linux.yml/badge.svg)](https://github.com/TahaKlai/NovaShell/actions/workflows/linux.yml)

A small interactive shell for Linux, written in C17. Follow one command from a line of text through `fork`, descriptor setup, `execvp` and `waitpid` in the [learning guide](LEARNING_GUIDE.md).

## Build and run

Use Ubuntu or Ubuntu under WSL2 with Make, GCC or Clang, Python 3 and standard Linux utilities. The shell links against libc. Run these commands in Ubuntu.

```sh
git clone https://github.com/TahaKlai/NovaShell.git
cd NovaShell
make test
./novash
```

From PowerShell in the project root, use `wsl.exe -d Ubuntu --exec make test`. Open an interactive Ubuntu terminal for job control. Type `help` for the quick reference and Ctrl+D on an empty line to exit.

## Terminal demo

Captured with `python3 tests/demo.py` in a disposable directory. ANSI colors are omitted here.

```text
✦ nova  orbit ❯ printf 'hello world' | tr a-z A-Z > output.txt
✦ nova  orbit ❯ cat <output.txt && echo
HELLO WORLD
✦ nova  orbit ❯ export STAR='red giant'
✦ nova  orbit ❯ printf '<%s>\n' "$STAR"
<red giant>
✦ nova  orbit ❯ false
✦ nova  orbit [1] ❯ printf 'status %s\n' $?
status 1
✦ nova  orbit ❯ exit
```

The prompt shows the current directory name and any nonzero status. Set `NO_COLOR=1` before starting for a plain prompt. Use `-q` or `--quiet` to hide the prompt. Piped scripts never receive a prompt.

## Language

```text
line       = pipeline { ("&&" | "||") pipeline } | pipeline "&"
pipeline   = command { "|" command }
command    = one or more words or redirects, with at least one word
redirect   = ("<" | ">" | ">>" | "2>") word
```

- Single quotes preserve literal bytes. Double quotes allow variables. Backslash quotes the next byte outside single quotes. Adjacent fragments form one argument. Empty quotes keep an empty argument.
- `$NAME` and `$?` expand before a selected pipeline runs. An unset name yields an empty argument. Expanded text remains one argument even with spaces or operators. Names start with a letter or underscore and continue with letters, digits or underscores.
- Operators can touch words. `2>` starts at a token boundary. Use `cmd 2>errors` for stderr. Files open left to right after pipeline setup. `>` and `2>` truncate, `>>` appends and `<` reads.
- Pipelines report the last stage. `&&` runs on success, `||` on failure, with equal precedence from left to right. Syntax errors return 2. Missing commands return 127, other exec failures 126 and signals usually yield 128 plus the signal number.

| Builtins | Behavior |
| --- | --- |
| `cd [path]`, `pwd` | Change directory (default HOME) or print the physical path. Use `pwd` for the current path, as `cd` leaves environment variables such as PWD unchanged. |
| `export X=value`, `unset X` | Modify the process environment. Multiple operands are processed in order. |
| `exit [integer]` | Use the low eight bits or the previous status. |
| `jobs`, `fg [%id]`, `bg [%id]` | List active jobs or resume one in the foreground or background. The default is the most recently added active job. Run these as standalone commands. |
| `help`, `history` | Display help or session history. Start with `./novash --history` to retain up to 100 interactive lines in memory. Leading whitespace skips recording. History can contain secrets and is never written automatically. |

Try `sleep 30 | cat`, press Ctrl+Z, then run `bg`, `jobs` and `fg`. Press Ctrl+C to interrupt. A trailing `&` starts one pipeline in the background. Background terminal reads can stop a job. Interactive exit sends active groups SIGHUP and SIGCONT. Standalone foreground builtins run in the parent. Changes in pipelines or background children stay local to those children.

## Scope and checks

This is a teaching subset. Use trusted text input. There is no globbing, field splitting, tilde expansion, command substitution, multiline syntax, comment syntax, semicolon sequencing, descriptor duplication syntax, line editor or persistent history. Unsupported syntax may be literal text. There is no sandbox. Commands run with your permissions.

```sh
make -B test CC=gcc EXTRA=-Werror
make -B test CC=clang EXTRA=-Werror
make -B test CC=gcc EXTRA='-Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -no-pie'
make clean
```

Tests use temporary directories, Linux `/proc` and Python's standard PTY support. Rebuild with `-B` when changing flags. See [project status](PROJECT_STATUS.md) for results.

## Linux x86-64 release

Download the archive and `SHA256SUMS` from [Releases](https://github.com/TahaKlai/NovaShell/releases). In a fresh directory containing both files, run the following in Ubuntu 24.04 x86-64.

```sh
sha256sum -c SHA256SUMS
tar -xzf novash-v0.1.0-linux-x86_64.tar.gz
cd novash-v0.1.0-linux-x86_64
./novash --help
make -B test
```

The archive includes a dynamically linked executable, source, tests and documentation. Build from source on other Linux targets.
