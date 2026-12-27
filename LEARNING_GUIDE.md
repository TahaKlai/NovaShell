# Learn Unix by tracing NovaShell

Start with `make test`. Open [main.c](src/main.c) and follow one iteration at a time. For each experiment, predict the output and which process changes state before running it. Use a fresh disposable directory for files.

## 1. Build a process model

`getline(&line, &cap, stdin)` can allocate or grow a buffer. Its return value counts bytes read, including a final newline if present. A negative result ends the loop. The shell removes that newline, accepts a final line without one, and skips empty token lists. The buffer belongs to the loop until `free(line)`. Unbuffered input keeps stdio from reading ahead into data a child may need.

`fork` returns twice on success. The parent sees the PID of the new process. The child sees zero. Each process has its own address space, initially backed on Linux by copy-on-write pages. Both descriptor tables point to the same underlying open file descriptions. A failure returns -1 in the parent and creates no child.

`execvp(argv[0], argv)` searches PATH for a name without a slash. Success replaces the child program while retaining its PID. Failure returns to the child, which reports the error and calls `_exit`. This avoids running parent cleanup or flushing copied parent stdio buffers. NovaShell flushes before a fork. A child builtin explicitly flushes its own output.

`waitpid` collects a child's state change. A terminated child keeps a small kernel record until reaped. Decode the integer with `WIFEXITED` before `WEXITSTATUS`, or `WIFSIGNALED` before `WTERMSIG`. A stop is a different event and the process can continue.

### Why the location of cd matters

Run `pwd`, `cd /`, then `pwd`. The working directory belongs to the process. A child inherits its initial directory and cannot change the parent's directory via `chdir`. A standalone foreground builtin therefore runs in the parent. Compare `cd /tmp | cat` followed by `pwd`. That change disappears with the first stage. The same rule explains why `exit` inside a pipeline leaves the interactive shell alive.

## 2. Trace two processes and a file

In NovaShell, run this in a scratch directory.

```text
printf 'hello world' | tr a-z A-Z > output.txt
```

1. [lexer.c](src/lexer.c) scans unquoted operator boundaries and keeps quote marks in the raw tokens. The space inside the single quotes belongs to the argument. An unfinished quote rejects the line.
2. [parser.c](src/parser.c) groups two commands and attaches a stdout redirect to the second. Expansion removes syntax quotes. The argument arrays end in null pointers. The filename is absent from both arrays.

```text
argv A = ["printf", "hello world", NULL]
argv B = ["tr", "a-z", "A-Z", NULL]

parent forks A and B and closes its data pipe descriptors

 A fd 1 ──► [write end | kernel pipe buffer | read end] ──► B fd 0
                                                            B fd 1 ──► output.txt
 A fd 2 ──► terminal                                        B fd 2 ──► terminal
```

3. [execute.c](src/execute.c) sets up a separate synchronization pipe called `gate`. Its only purpose is to delay child execution until the group is ready. The data pipe comes from `pipe(p)`. `p[0]` reads and `p[1]` writes. Descriptor numbers vary, so always reason in terms of ownership.
4. A calls `dup2(p[1], 1)`. This replaces stdout and leaves a second reference at the original number. A closes both original ends. The parent drops its writer immediately and keeps the reader just long enough to fork B.
5. B duplicates the inherited reader onto fd 0, closes the original, then opens `output.txt` with `O_WRONLY | O_CREAT | O_TRUNC`. Mode 0666 is filtered by the process umask. B duplicates that descriptor onto fd 1 and closes the temporary descriptor. An explicit redirect wins over a pipeline connection.
6. Both programs can now run concurrently. A writes 11 bytes without a newline. When it exits, B drains the buffer, reads EOF, and finishes writing `HELLO WORLD`. Run `wc -c <output.txt` to verify 11. The shell waits for every stage and reports B's status even if A exits last.

### Two distinct hangs

A read from an empty pipe blocks while any writer still exists. If the parent accidentally retains a writer, B waits for input while the parent waits for B. Closing a descriptor in A cannot close the parent's copy.

A full pipe can also block the writer. Waiting for A before starting B works on small inputs and deadlocks on large ones. Try `seq 200000 | cat | wc -l`. NovaShell launches all stages first and carries only the previous reader to the next iteration. For the reverse case, `yes | head -n 1` checks that the producer loses its readers and receives SIGPIPE.

### Redirection in the parent

Try `pwd >here` and then `pwd`. Before the first change to a target fd, the parent saves it with `dup`. It applies redirects in order, runs the builtin, flushes buffered output, restores each original with `dup2` and closes the saved copies. Even if a later open fails, restoration still runs. Earlier file creation or truncation cannot be undone.

## 3. Ownership, expansion and status

| Allocation | Lifetime |
| --- | --- |
| Raw `strndup` tokens and their vector | One iteration, released by `release` after parsing or by the lexer on failure |
| Command, argument and redirect arrays | One call to `run`. Slots first borrow raw words, then point into the expanded strings |
| Expanded strings | Collected in the null-terminated `owned` vector until the list finishes |
| Job and trailing Process array | One allocation retained until completion or cleanup. The command name is copied because the input goes away |
| History | Up to 100 private line copies, freed on eviction or exit |

`calloc` zeroes pointers and counters on the target Linux platform. The extra empty slot terminates each argv. For growth, `realloc` may move memory. Save its result in a temporary pointer so that failure leaves the original allocation available for cleanup. Never free a borrowed `getenv` pointer. Expansion copies its bytes.

Run these experiments.

```text
export X='a b' && printf '<%s>\n' $X "$X" '$X'
false && printf never >skipped || printf 'previous=%s\n' $?
unset X && printf '<%s>\n' "$X"
```

Expect three lines containing `<a b>`, `<a b>` and `<$X>`, then `previous=1` and finally `<>`. A skipped command has no redirection side effect. The parser checks syntax across the whole list first. It expands only the next selected pipeline, so `export` and the previous status are visible immediately. Expanding before tokenization would allow values containing `|` to become operators. Here a word remains one argument.

## 4. Own the terminal

A PID identifies one process. A PGID identifies a group, typically led by the first pipeline child. The controlling terminal has a foreground PGID. The terminal driver directs keyboard signals to that group. [jobs.c](src/jobs.c) maintains the shell group, terminal settings and one record per pipeline.

- Both parent and child call `setpgid` to avoid depending on scheduling order. Each child closes its gate writer and waits for EOF on its gate reader. The parent hands the terminal to the foreground group with `tcsetpgrp` before releasing the gate. This prevents an early read by a background group.
- Children restore ordinary signal dispositions. Ctrl+C usually terminates the foreground job with SIGINT, producing 130. Ctrl+Z sends SIGTSTP. `waitpid(-pgid, ..., WUNTRACED | WCONTINUED)` reports children in that group. The shell waits until all living members are stopped or all have exited.
- The shell reclaims the terminal and restores settings. `bg` continues the group with `kill(-pgid, SIGCONT)`. `fg` hands it the terminal first and restores saved job modes where available. A background `cat` reading the terminal normally stops with SIGTTIN.
- Signals can arrive between checking child state and sleeping. NovaShell blocks SIGCHLD while manipulating the list, drains `waitpid` with `WNOHANG` and temporarily unblocks notifications atomically in `pselect`. Multiple exits can produce a single notification. The handler only sets a `volatile sig_atomic_t` flag for SIGINT. Allocation, printing and list manipulation happen outside handlers.

Try `sleep 30 | cat`, Ctrl+Z, `jobs`, `bg %1`, `fg %1` and Ctrl+C in a fresh session. Then run `echo $?`. The PTY test uses a child session with a controlling terminal, waits for foreground ownership, and sends the actual control bytes. A plain stdin pipe cannot test that mechanism.

## 5. Debug a failure you can reproduce

Read [the integration tests](tests/test.py) and find `limit_fds`. Draw a descriptor table with seven slots. The three standard streams, two gate descriptors and the first pipe fill it. Once the parent drops its writer there is only one slot free. A second pipe needs two. Predict the outcome of `sleep 30|cat|cat` in this constrained child.

Run `make test`. The test requires the next `pwd` to succeed within four seconds. Follow the error branch into `abort_job`. It signals just the PIDs successfully created, waits for them and discards the record. Opening the gate too early would let a partial pipeline execute side effects. For another exercise, use `ls /proc/self/fd | wc -l` before and after repeated redirected builtins. Explain why the listing includes a descriptor for the directory itself.

For memory debugging, use the sanitizer build in the README. Rebuild without sanitizers before running `valgrind --leak-check=full --track-fds=yes ./novash`. Test failed exec, a bad redirect and an unterminated quote. Read the PID on each report. A failed-exec child calls `_exit` with inherited allocations still reachable. Check the parent's final heap and compare descriptors against the inherited baseline.

## Interview practice

1. What changes across `fork` and `execvp`? Explain PID, address space, working directory and descriptors separately.
2. Why can `dup2` succeed and the reader still hang? Count all remaining writers including the parent.
3. Why does `false | true` succeed? Identify which process supplies the result and which processes require reaping.
4. How do you distinguish an exited child from a stopped one? Explain which wait macros are valid for each event.
5. What race does `pselect` close? Draw an exit between a nonblocking wait and an ordinary blocking read.
6. Why copy the job name? Identify the moment the parser releases the original storage.
7. What would you change to support `2>&1`? Sketch ordered redirection operations and predict how reversing them changes the result. This syntax is an exercise outside the current grammar.
