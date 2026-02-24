# tasker — Task Tracker CLI (C11, Linux)

A CLI task manager written in **C11** for Linux/Ubuntu: add tasks, list/filter/sort, search, import/export, mark done, remove, and **undo** via a journal file.  
Data is stored in a binary database file (`tasks.db`). Concurrent runs are protected with a file lock (`flock`).

---

## Features

- Add tasks with an optional due date (`add -t ... -d YYYY-MM-DD`)
- List tasks with filters (`--open/--done/--all`)
- Sorting (`--sort id|due`) and reverse order (`--desc`)
- Search by substring (`search -q "text"`)
- Mark done (`done <id>`)
- Remove tasks (`rm <id>`)
- Export to text (`export -o tasks.txt`)
- Import from text (`import -i tasks.txt`)
- Stats (`stats`)
- Undo last operation (`undo`)
- Logging (`-v` debug, `-q` quiet)
- No external libraries (libc + POSIX only)

---

## Project layout

```text
tasker/
  Makefile
  README.md
  .gitignore
  include/
  src/
  tests/

##Requirements (Ubuntu)
sudo apt update
sudo apt install -y build-essential valgrind git

##Build
make build

##Help
./tasker -h

##Tests
make test
./tests_runner

##Valgrind (tests)
valgrind --leak-check=full ./tests_runner

##Valgrind (app)
valgrind --leak-check=full ./tasker list --all

##CLI examples (5+)

# 1) add tasks
./tasker add -t "Learn C" -d 2026-03-01
./tasker add -t "Pay bills" -d 2026-03-03

# 2) list all, sorted by due date
./tasker list --all --sort due

# 3) search
./tasker search --all -q "learn"

# 4) mark done
./tasker done 1

# 5) export
./tasker export -o tasks.txt

# 6) import
./tasker import -i tasks.txt

# 7) undo last operation
./tasker undo

# 8) stats
./tasker stats

##Data files

#By default the app creates files in the current directory:

tasks.db — binary database

tasks.db.journal — journal used by undo

#You can specify a custom DB path:

./tasker -f /tmp/my.db list --all

##GitHub submission checklist

 make build succeeds

 make test succeeds (10+ tests)

 valgrind --leak-check=full ./tests_runner shows 0 errors and no leaks

 Repo contains: README.md, Makefile, sources, tests

 .gitignore excludes binaries, *.o, DB/journal files

 Clean commit history with meaningful messages
