# HW2 - Work Plan (Dispatcher/Worker with pthreads)

> **Internal working document - NOT part of the submission.** The Moodle archive is built only from `hw2/src` (Makefile + `.c`/`.h`), plus `test.txt` and `hw2_<id1>_<id2>.pdf`. Nothing under `ben/` or `docs/` goes into it.

> **Location:** the `ben/hw2/` folder and the `ben/hw2` branch are Ben's only, to avoid git conflicts with Amit working in parallel. Shared files (`hw2/src`, `docs/hw2`, `.gitignore`, CI) are changed only after coordinating.

Assignment: [`hw2.pdf`](./hw2.pdf). Usage: `hw2 cmdfile.txt num_threads num_counters log_enabled`.

Every stage ends with a check on the VM (Ubuntu, user `osboxes`, repo at `~/OS-TAU`).

---

## Stage 0 - Environment

- [ ] `cd ~/OS-TAU && git pull`, then `git checkout ben/hw2`.
- [ ] Same layout as hw1: `hw2/src`, `hw2/tests`, `hw2/scripts`.
- [ ] Makefile: same flags as hw1 (`-Wall -Wextra -Werror -pedantic -std=c99 -D_POSIX_C_SOURCE=200809L -g`) plus `-pthread`. Executable name: `hw2`. `all` and `clean` are `.PHONY`.
- [ ] Add `hw2` and `hw2_*/` to `.gitignore`; update `CLAUDE.md` and CI.
- **Check:** `make` and `make clean` run with no warnings.

## Stage 1 - Arguments and initialization (no threads yet)

- [ ] Exactly 4 arguments, in range: threads 1..4096, counters 0..100, log 0 or 1.
- [ ] Create `count00.txt` .. `countNN.txt`, each containing `0\n` (`%lld` format).
- [ ] Record start time with `clock_gettime(CLOCK_MONOTONIC)`; write `elapsed_ms()` returning `long long`.
- **Check:** run with bad arguments, then `ls count*` and `cat count05.txt`.

## Stage 2 - Line parsing

- [ ] Pure function: line in, struct out - line type (`dispatcher_msleep` / `dispatcher_wait` / `worker` / empty), array of basic commands, index of `repeat` (or -1).
- [ ] Handle any number of spaces, `;` as separator, trailing `\n` or `\r\n`, lines up to 1024 chars.
- [ ] `repeat x`: commands before it run once; the range after it runs x times. At most one `repeat` per line.
- **Check:** print the parsed struct for every line of a test file, still without threads.

## Stage 3 - Counters on disk

- [ ] `counter_add(idx, delta)`: lock that counter's `pthread_mutex`, open file `r+`, read `%lld`, `rewind`, write, close.
- [ ] One mutex per counter, so different counters update in parallel.
- [ ] Counters must NOT be kept in memory and written only at the end - explicit requirement.
- **Check:** direct calls from main; verify file values.

## Stage 4 - Work queue and workers (the core)

- [ ] `job_t`: copy of the line, parsed commands, `read_time_ms`, `next`.
- [ ] Queue: FIFO linked list guarded by `q_mutex`.
- [ ] Condition variables:
  - `cv_not_empty`: workers wait in `while (queue empty && !shutdown)`.
  - `cv_all_done`: dispatcher waits during `dispatcher_wait` in `while (pending > 0)`.
- [ ] `pending` is incremented on enqueue and decremented only when a job **finishes** (not when it is dequeued). When it reaches 0, `broadcast` on `cv_all_done`.
- [ ] Shutdown: dispatcher waits for `pending == 0`, sets `shutdown`, broadcasts `cv_not_empty`, then `pthread_join` on all threads.
- [ ] 4096 threads: shrink stack with `pthread_attr_setstacksize` (e.g. 256KB); check `pthread_create` return value.
- [ ] `msleep` via `nanosleep`, looping on `EINTR`. (`usleep` is not available under POSIX 2008.)
- [ ] No busy waiting anywhere.
- **Check:** 1000 lines of `worker increment 0` with 8 threads -> `count00.txt` must be exactly 1000.

## Stage 5 - Logs and statistics

- [ ] If `log_enabled == 1`: worker i opens `threadXX.txt` (in `pthread_create` order). The file is private to its thread, so no locking.
  - `TIME %lld: START job %s`, then `TIME %lld: END job %s`.
- [ ] Dispatcher writes `TIME %lld: read cmd line: %s` to `dispatcher.txt` for every line it reads.
- [ ] On job end, under `stats_mutex`: add to sum, update min/max, increment count. Turnaround = end time - `read_time_ms`.
- [ ] `stats.txt`: exactly 5 lines in the assignment's format; average as `%f`.
- **Check:** START/END times match the msleeps; stats consistent with the logs.

## Stage 6 - Testing (`hw2/tests/run_tests.sh`)

- [ ] Each test compares final counter-file values to expected values. Cover increment, decrement, repeat, `dispatcher_wait` mid-file, and 1 / 4 / 4096 threads.
- [ ] `valgrind --tool=helgrind` and `valgrind --tool=drd` for races.
- [ ] Separate build with `-fsanitize=thread`.
- [ ] `valgrind --leak-check=full` for leaks.
- [ ] Busy-wait check: `dispatcher_msleep 5000` with 100 threads; `/usr/bin/time -v` or `top` should show ~0% CPU.
- [ ] Build the archive on the VM only (Windows produces CRLF).

## Stage 7 - Submission materials

- [ ] `test.txt`: one command file covering every command type.
- [ ] `hw2_<id1>_<id2>.pdf`: architecture, synchronization (what each mutex / condition variable protects), edge-case decisions, how it was tested.
- [ ] Comments in the code.
- [ ] Adapt `package_submission.sh` for hw2: folder `hw2_<id1>_<id2>/` with Makefile, `.c`, `.h`, `test.txt`; the PDF is also uploaded to Moodle. Verify with `tar -tzvf`.

---

## Open decisions (document in the submission PDF)

| Issue | Proposal |
| --- | --- |
| Counter out of range (`x >= num_counters`) or unknown command | Print error to stderr, skip the whole line, continue (decided in stage 2) |
| Trailing `\n` in the line copied to logs | Strip `\n` (and `\r`), add a single `\n` |
| Does `dispatcher.txt` log `worker` lines too | Yes ("each time it reads a line") |
| No jobs at all (count = 0) | min, max, sum = 0; average 0.000000 |
| Empty lines | Not executed, but logged in dispatcher.txt like every line read (decided in stage 5) |
| `pthread_create` fails (e.g. EAGAIN: terminal cgroup `pids.max` = 2272 on the VM) | Print error, release started workers, exit 1. Test 4096 threads with `systemd-run --user --scope -p TasksMax=4500` |

## Work split (proposal)

- One partner takes stages 1-3 and 7, the other stages 4-5. Stage 6 together.
- Ben should write stage 4 himself - it is closest to exam question 2.
