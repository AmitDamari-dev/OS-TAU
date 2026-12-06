# OS-TAU: Operating Systems (0512.4402) - Tel Aviv University

Repository for Tel Aviv University's **Operating Systems (0512.4402)** coursework, programming labs, and XV6 kernel experiments.

---

## ðŸ“Œ Course Dashboard & Assignments

| Assignment | Topic | Status | Language / Env | Directory |
| :--- | :--- | :---: | :---: | :--- |
| **HW1** | Custom Linux Shell (`hw1shell`), Process Lifecycle & Job Control | ðŸŸ¢ In Progress | C99 / POSIX Linux | [`hw1/`](./hw1/) |
| **HW2** | Multithreading & Synchronization (`pthreads`) | âšª Planned | C99 / POSIX Threads | `ben/hw2/` (alt. impl. archived in `archive/hw2-amit/`) |
| **HW3** | XV6 System Calls & Process Management | âšª Planned | C / XV6 (x86) | `hw3/` |
| **HW4** | XV6 Memory Management & Paging | âšª Planned | C / XV6 (x86) | `hw4/` |
| **HW5** | File Systems & Storage | âšª Planned | C / XV6 / Linux | `hw5/` |

---

## ðŸ› ï¸ Environment & Prerequisites

The coursework runs in a standard Linux POSIX environment (Ubuntu 22.04 LTS recommended) and later in the MIT XV6 x86 teaching operating system via QEMU.

### Essential Packages
```bash
sudo apt update
sudo apt install -y build-essential manpages-dev qemu-system git net-tools valgrind gdb
```

### Compiler Standards
- Compiler: `gcc`
- Flags: `-Wall -Wextra -Werror -pedantic -std=c99 -D_POSIX_C_SOURCE=200809L -g`
- Strict Policy: Treat compiler warnings as fatal errors. Zero compiler warnings allowed.
- Zero Leaks: Every dynamic memory allocation must be freed, and all file descriptors and child processes reaped.

---

## ðŸ“‚ Repository Structure

```
OS-TAU/
â”œâ”€â”€ README.md                     # Semester dashboard, assignment status, environment quickstart
â”œâ”€â”€ AGENTS.md                     # Persistent AI Agent instructions, C coding standards, TAU rules
â”œâ”€â”€ .gitignore                    # Ignore *.o, .tgz, executables, valgrind logs, core dumps
â”œâ”€â”€ docs/
â”‚   â”œâ”€â”€ COURSE_STANDARDS.md       # Syscall error handling patterns, Makefile rules, tar packaging specs
â”‚   â””â”€â”€ hw1/
â”‚       â”œâ”€â”€ hw1.pdf               # Official HW1 assignment specification PDF
â”‚       â””â”€â”€ DESIGN.md             # Deep-dive architecture, state machine & edge-case analysis
â””â”€â”€ hw1/
    â”œâ”€â”€ README.md                 # HW1 build, test, and submission manual
    â”œâ”€â”€ src/                      # Clean source directory (packaged into hw1_<id1>[_<id2>])
    â”‚   â”œâ”€â”€ Makefile
    â”‚   â”œâ”€â”€ hw1shell.c
    â”‚   â””â”€â”€ hw1shell.h
    â”œâ”€â”€ tests/
    â”‚   â””â”€â”€ run_tests.sh          # Automated black-box, edge-case & Valgrind test suite
    â””â”€â”€ scripts/
        â””â”€â”€ package_submission.sh # Builds & verifies Moodle-compliant hw1_<id1>[_<id2>].tgz
```

---

## ðŸš€ Quickstart: Homework 1 (`hw1shell`)

### Build
```bash
cd hw1/src
make
```

### Run
```bash
./hw1shell
```

### Run Automated Tests & Valgrind
```bash
cd hw1/tests
bash run_tests.sh
```

### Package Submission for Moodle
```bash
cd hw1/scripts
bash package_submission.sh <ID1> [ID2]
```
