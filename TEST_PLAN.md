# Osaka Shell Test Plan

## Test Environment
- **Platform**: Custom bare-metal x86 32-bit OS running in QEMU
- **Shell**: Osaka Shell with EXT2 filesystem
- **Initial State**: Fresh boot with only `shell` and `snake` files in root directory

---

## Test Cases

### **FILESYSTEM - Basic Operations**

---

#### TC-01: pwd - Display Current Directory
| Item | Description |
|------|-------------|
| **Goal** | Verify pwd shows current working directory |
| **Commands** | `pwd` |
| **Expected Output** | `/` (root directory on fresh boot) |
| **Pass Criteria** | Output displays `/` with newline |

---

#### TC-02: ls - List Directory Contents
| Item | Description |
|------|-------------|
| **Goal** | Verify ls shows files in current directory |
| **Commands** | `ls` |
| **Expected Output** | `shell  snake` (or similar, files colored cyan for dirs, white for files) |
| **Pass Criteria** | Shows `shell` and `snake` files (from inserter) |

---

#### TC-03: mkdir - Create Single Directory
| Item | Description |
|------|-------------|
| **Goal** | Verify mkdir creates a new directory |
| **Commands** | `mkdir testdir` then `ls` |
| **Expected Output** | `ls` shows `testdir/` in cyan color |
| **Pass Criteria** | Directory created successfully, shown with `/` suffix |

---

#### TC-04: mkdir - Create Nested Directories (Path)
| Item | Description |
|------|-------------|
| **Goal** | Verify mkdir creates nested directories |
| **Commands** | `mkdir a/b/c` then `ls a` then `ls a/b` |
| **Expected Output** | `ls a` shows `b/`, `ls a/b` shows `c/` |
| **Pass Criteria** | All directories in path created automatically |

---

#### TC-05: cd - Change to Subdirectory
| Item | Description |
|------|-------------|
| **Goal** | Verify cd changes working directory |
| **Commands** | `mkdir mydir` → `cd mydir` → `pwd` |
| **Expected Output** | `/mydir` |
| **Pass Criteria** | pwd shows new path, prompt may change |

---

#### TC-06: cd - Navigate to Parent Directory
| Item | Description |
|------|-------------|
| **Goal** | Verify cd .. navigates to parent |
| **Commands** | `cd mydir` → `cd ..` → `pwd` |
| **Expected Output** | `/` |
| **Pass Criteria** | Returns to root directory |

---

#### TC-07: cd - Absolute Path Navigation
| Item | Description |
|------|-------------|
| **Goal** | Verify cd with absolute path |
| **Commands** | `mkdir /test/sub` → `cd /test/sub` → `pwd` |
| **Expected Output** | `/test/sub` |
| **Pass Criteria** | Successfully navigates using absolute path |

---

#### TC-08: touch - Create Empty File
| Item | Description |
|------|-------------|
| **Goal** | Verify touch creates an empty file |
| **Commands** | `touch newfile.txt` → `ls` |
| **Expected Output** | `ls` shows `newfile.txt` |
| **Pass Criteria** | File appears in directory listing |

---

#### TC-09: echo - Write to File (Redirect)
| Item | Description |
|------|-------------|
| **Goal** | Verify echo with > redirection |
| **Commands** | `echo "Hello World" > hello.txt` → `cat hello.txt` |
| **Expected Output** | `Hello World` |
| **Pass Criteria** | File created with correct content |

---

#### TC-10: echo - Append to File
| Item | Description |
|------|-------------|
| **Goal** | Verify echo with >> append |
| **Commands** | `echo "Line 1" > test.txt` → `echo "Line 2" >> test.txt` → `cat test.txt` |
| **Expected Output** | `Line 1` and `Line 2` on separate lines |
| **Pass Criteria** | Both lines present in file |

---

#### TC-11: cat - Display File Contents
| Item | Description |
|------|-------------|
| **Goal** | Verify cat shows file contents |
| **Commands** | `echo "test content" > file.txt` → `cat file.txt` |
| **Expected Output** | `test content` |
| **Pass Criteria** | Correct content displayed |

---

#### TC-12: cp - Copy File
| Item | Description |
|------|-------------|
| **Goal** | Verify cp duplicates a file |
| **Commands** | `echo "original" > orig.txt` → `cp orig.txt copy.txt` → `cat copy.txt` |
| **Expected Output** | `original` |
| **Pass Criteria** | Copy has same content as original |

---

#### TC-13: cp -r - Copy Directory Recursively  
| Item | Description |
|------|-------------|
| **Goal** | Verify recursive directory copy |
| **Commands** | `mkdir srcdir` → `echo "data" > srcdir/file.txt` → `cp -r srcdir destdir` → `cat destdir/file.txt` |
| **Expected Output** | `data` |
| **Pass Criteria** | Directory and contents copied |

---

#### TC-14: mv - Rename File
| Item | Description |
|------|-------------|
| **Goal** | Verify mv renames a file |
| **Commands** | `touch old.txt` → `mv old.txt new.txt` → `ls` |
| **Expected Output** | `new.txt` shown, `old.txt` not present |
| **Pass Criteria** | Only new filename exists |

---

#### TC-15: rm - Remove File
| Item | Description |
|------|-------------|
| **Goal** | Verify rm deletes a file |
| **Commands** | `touch todelete.txt` → `rm todelete.txt` → `ls` |
| **Expected Output** | `todelete.txt` no longer in listing |
| **Pass Criteria** | File removed from directory |

---

#### TC-16: rm -r - Remove Directory Recursively
| Item | Description |
|------|-------------|
| **Goal** | Verify rm -r removes directory and contents |
| **Commands** | `mkdir deldir` → `touch deldir/file.txt` → `rm -r deldir` → `ls` |
| **Expected Output** | `deldir` not in listing (may prompt for confirmation, enter 'y') |
| **Pass Criteria** | Directory and all contents removed |

---

### **FILESYSTEM - Search Operations**

---

#### TC-17: find - Recursive Directory Listing
| Item | Description |
|------|-------------|
| **Goal** | Verify find lists files recursively |
| **Commands** | `mkdir searchdir` → `touch searchdir/a.txt` → `mkdir searchdir/sub` → `find searchdir` |
| **Expected Output** | Shows `searchdir/`, `searchdir/a.txt`, `searchdir/sub/` |
| **Pass Criteria** | All files and directories listed recursively |

---

#### TC-18: find -name - Search by Name Pattern
| Item | Description |
|------|-------------|
| **Goal** | Verify find with -name filter |
| **Commands** | `touch file1.txt` → `touch file2.log` → `find . -name txt` |
| **Expected Output** | Shows entries containing "txt" |
| **Pass Criteria** | Only matching files shown |

---

#### TC-19: find -type - Filter by Type
| Item | Description |
|------|-------------|
| **Goal** | Verify find -type d shows only directories |
| **Commands** | `mkdir dir1` → `touch file1` → `find . -type d` |
| **Expected Output** | Shows only directories (dir1, .) |
| **Pass Criteria** | Files excluded from output |

---

#### TC-20: grep - Search Pattern in File
| Item | Description |
|------|-------------|
| **Goal** | Verify grep finds pattern and highlights |
| **Commands** | `echo "hello world" > grp.txt` → `echo "goodbye world" >> grp.txt` → `grep world grp.txt` |
| **Expected Output** | Both lines displayed, "world" highlighted in red |
| **Pass Criteria** | Matching lines shown with pattern highlighted |

---

#### TC-21: grep -i - Case Insensitive Search
| Item | Description |
|------|-------------|
| **Goal** | Verify grep -i ignores case |
| **Commands** | `echo "HELLO world" > ci.txt` → `grep -i hello ci.txt` |
| **Expected Output** | Line displayed with "HELLO" highlighted |
| **Pass Criteria** | Case insensitive match works |

---

#### TC-22: grep -n - Show Line Numbers
| Item | Description |
|------|-------------|
| **Goal** | Verify grep -n shows line numbers |
| **Commands** | `echo "line one" > ln.txt` → `echo "line two" >> ln.txt` → `grep -n line ln.txt` |
| **Expected Output** | `1:line one` and `2:line two` with line numbers |
| **Pass Criteria** | Line numbers prefixed to output |

---

#### TC-23: whereis - Locate File
| Item | Description |
|------|-------------|
| **Goal** | Verify whereis finds file location |
| **Commands** | `whereis shell` |
| **Expected Output** | `shell:` followed by `/shell` |
| **Pass Criteria** | Full path to shell displayed |

---

### **PROCESS MANAGEMENT**

---

#### TC-24: ps - List Processes
| Item | Description |
|------|-------------|
| **Goal** | Verify ps shows running processes |
| **Commands** | `ps` |
| **Expected Output** | Table with PID, STATE, NAME columns showing at least shell process |
| **Pass Criteria** | Shell process visible (typically PID 1, state RUNNING or READY) |

---

#### TC-25: exec - Execute Program
| Item | Description |
|------|-------------|
| **Goal** | Verify exec runs external program |
| **Commands** | `exec snake` |
| **Expected Output** | `[Process started: PID X]` message, snake game starts |
| **Pass Criteria** | New process created with valid PID, program runs |

---

#### TC-26: kill - Terminate Process
| Item | Description |
|------|-------------|
| **Goal** | Verify kill terminates a process |
| **Commands** | `exec snake` → `ps` (note snake PID) → `kill <PID>` → `ps` |
| **Expected Output** | Process killed message, process no longer in ps output |
| **Pass Criteria** | Target process terminated |

---

#### TC-27: clock/uptime - Display System Time
| Item | Description |
|------|-------------|
| **Goal** | Verify clock shows system uptime |
| **Commands** | `clock` |
| **Expected Output** | `System uptime: HH:MM:SS (XXXX ticks)` |
| **Pass Criteria** | Time format valid, ticks increasing |

---

### **EDGE CASES**

---

#### TC-28: cd to Non-Existent Directory
| Item | Description |
|------|-------------|
| **Goal** | Verify proper error for invalid cd |
| **Commands** | `cd nonexistent` |
| **Expected Output** | Error message like `cd: nonexistent: No such file or directory` |
| **Pass Criteria** | Error displayed, current directory unchanged |

---

#### TC-29: cat Non-Existent File
| Item | Description |
|------|-------------|
| **Goal** | Verify proper error for missing file |
| **Commands** | `cat nofile.txt` |
| **Expected Output** | `cat: nofile.txt: No such file` |
| **Pass Criteria** | Appropriate error message |

---

#### TC-30: mkdir Existing Directory
| Item | Description |
|------|-------------|
| **Goal** | Verify error when directory exists |
| **Commands** | `mkdir existdir` → `mkdir existdir` |
| **Expected Output** | `mkdir: cannot create directory 'existdir': File exists` |
| **Pass Criteria** | Error message, no crash |

---

#### TC-31: rm Non-Existent File
| Item | Description |
|------|-------------|
| **Goal** | Verify error for removing missing file |
| **Commands** | `rm ghostfile.txt` |
| **Expected Output** | `rm: cannot remove 'ghostfile.txt': No such file` |
| **Pass Criteria** | Error displayed gracefully |

---

#### TC-32: Empty Command
| Item | Description |
|------|-------------|
| **Goal** | Verify shell handles empty input |
| **Commands** | Press Enter with no input |
| **Expected Output** | New prompt line, no error |
| **Pass Criteria** | Shell continues normally |

---

### **NEGATIVE CASES**

---

#### TC-33: Invalid Command
| Item | Description |
|------|-------------|
| **Goal** | Verify unknown command error |
| **Commands** | `invalidcmd` |
| **Expected Output** | `Unknown command: invalidcmd` or `invalidcmd: command not found` |
| **Pass Criteria** | Error message displayed |

---

#### TC-34: mkdir Without Arguments
| Item | Description |
|------|-------------|
| **Goal** | Verify mkdir requires argument |
| **Commands** | `mkdir` |
| **Expected Output** | `mkdir: missing operand` |
| **Pass Criteria** | Usage error displayed |

---

#### TC-35: cp Missing Destination
| Item | Description |
|------|-------------|
| **Goal** | Verify cp requires two arguments |
| **Commands** | `touch src.txt` → `cp src.txt` |
| **Expected Output** | `cp: missing destination operand` |
| **Pass Criteria** | Error for missing argument |

---

#### TC-36: kill Invalid PID
| Item | Description |
|------|-------------|
| **Goal** | Verify kill handles invalid PID |
| **Commands** | `kill 999` |
| **Expected Output** | `kill: no such process` or `kill: (999) - No such process` |
| **Pass Criteria** | Error message, no crash |

---

#### TC-37: kill Shell Process (Self)
| Item | Description |
|------|-------------|
| **Goal** | Verify cannot kill shell |
| **Commands** | `kill 1` (assuming shell is PID 1) |
| **Expected Output** | Error or ignored (shell survives) |
| **Pass Criteria** | Shell continues running |

---

#### TC-38: grep Without Pattern
| Item | Description |
|------|-------------|
| **Goal** | Verify grep requires pattern |
| **Commands** | `grep` |
| **Expected Output** | `grep: missing pattern` or usage message |
| **Pass Criteria** | Error for missing argument |

---

#### TC-39: exec Non-Existent Program  
| Item | Description |
|------|-------------|
| **Goal** | Verify exec handles missing program |
| **Commands** | `exec notaprogram` |
| **Expected Output** | `exec: failed to start process` |
| **Pass Criteria** | Error message, shell continues |

---

### **PATH HANDLING**

---

#### TC-40: cat with Relative Path
| Item | Description |
|------|-------------|
| **Goal** | Verify cat works with path |
| **Commands** | `mkdir subdir` → `echo "content" > subdir/file.txt` → `cat subdir/file.txt` |
| **Expected Output** | `content` |
| **Pass Criteria** | File read from subdirectory |

---

#### TC-41: ls with Absolute Path
| Item | Description |
|------|-------------|
| **Goal** | Verify ls accepts path argument |
| **Commands** | `mkdir /pathtest` → `touch /pathtest/item.txt` → `ls /pathtest` |
| **Expected Output** | Shows `item.txt` |
| **Pass Criteria** | Lists specified directory |

---

#### TC-42: Multiple cd and pwd
| Item | Description |
|------|-------------|
| **Goal** | Verify path tracking through navigation |
| **Commands** | `mkdir -p /a/b/c` → `cd /a/b/c` → `pwd` → `cd ..` → `pwd` → `cd ..` → `pwd` |
| **Expected Output** | `/a/b/c` → `/a/b` → `/a` |
| **Pass Criteria** | Path correctly tracked |

---

### **UTILITY COMMANDS**

---

#### TC-43: clear - Clear Screen
| Item | Description |
|------|-------------|
| **Goal** | Verify clear clears screen |
| **Commands** | `ls` → `clear` |
| **Expected Output** | Screen cleared, cursor at top |
| **Pass Criteria** | Previous output no longer visible |

---

#### TC-44: help - Show Commands
| Item | Description |
|------|-------------|
| **Goal** | Verify help lists available commands |
| **Commands** | `help` |
| **Expected Output** | List of available commands with brief descriptions |
| **Pass Criteria** | All commands listed (cd, ls, mkdir, cat, etc.) |

---

#### TC-45: man - Show Manual Page
| Item | Description |
|------|-------------|
| **Goal** | Verify man shows detailed help |
| **Commands** | `man grep` |
| **Expected Output** | Detailed manual page with NAME, SYNOPSIS, DESCRIPTION, OPTIONS, EXAMPLES |
| **Pass Criteria** | Formatted manual page displayed |

---

### **PIPELINE COMMANDS**

---

#### TC-46: Simple Pipeline - ls | grep
| Item | Description |
|------|-------------|
| **Goal** | Verify basic pipeline between two commands |
| **Commands** | `touch file1.txt` → `touch file2.log` → `ls \| grep txt` |
| **Expected Output** | Only `file1.txt` shown (entries containing "txt") |
| **Pass Criteria** | grep filters ls output correctly |

---

#### TC-47: Pipeline - cat | grep
| Item | Description |
|------|-------------|
| **Goal** | Verify cat output piped to grep |
| **Commands** | `echo "hello world" > test.txt` → `echo "hello osaka" >> test.txt` → `echo "goodbye" >> test.txt` → `cat test.txt \| grep hello` |
| **Expected Output** | Two lines containing "hello" displayed |
| **Pass Criteria** | grep filters cat output, shows matching lines |

---

#### TC-48: Pipeline - ls | head
| Item | Description |
|------|-------------|
| **Goal** | Verify head limits output to first N lines |
| **Commands** | Create multiple files → `ls \| head -n 3` |
| **Expected Output** | Only first 3 entries from ls |
| **Pass Criteria** | Output limited to specified number of lines |

---

#### TC-49: Pipeline - ls | tail  
| Item | Description |
|------|-------------|
| **Goal** | Verify tail shows last N lines |
| **Commands** | Create multiple files → `ls \| tail -n 2` |
| **Expected Output** | Only last 2 entries from ls |
| **Pass Criteria** | Output limited to last N lines |

---

#### TC-50: Pipeline - ls | wc -l
| Item | Description |
|------|-------------|
| **Goal** | Verify wc counts lines |
| **Commands** | `touch a.txt` → `touch b.txt` → `touch c.txt` → `ls \| wc -l` |
| **Expected Output** | Number `3` (or count of files) |
| **Pass Criteria** | Correct line count displayed |

---

#### TC-51: Pipeline - ls | wc (all counts)
| Item | Description |
|------|-------------|
| **Goal** | Verify wc shows lines, words, and characters |
| **Commands** | `ls \| wc` |
| **Expected Output** | Three numbers: lines, words, characters (e.g., `3 3 24`) |
| **Pass Criteria** | All three counts displayed |

---

#### TC-52: Pipeline - ls | sort
| Item | Description |
|------|-------------|
| **Goal** | Verify sort orders lines alphabetically |
| **Commands** | `touch zebra.txt` → `touch alpha.txt` → `touch beta.txt` → `ls \| sort` |
| **Expected Output** | `alpha.txt`, `beta.txt`, `zebra.txt` (alphabetical order) |
| **Pass Criteria** | Output sorted A-Z |

---

#### TC-53: Pipeline - ls | sort -r
| Item | Description |
|------|-------------|
| **Goal** | Verify sort -r reverses order |
| **Commands** | `ls \| sort -r` |
| **Expected Output** | Files in reverse alphabetical order (Z-A) |
| **Pass Criteria** | Output sorted in reverse |

---

#### TC-54: Pipeline - ls | sort | uniq
| Item | Description |
|------|-------------|
| **Goal** | Verify uniq removes duplicates |
| **Commands** | `ls \| sort \| uniq` |
| **Expected Output** | Unique entries only |
| **Pass Criteria** | No duplicate lines in output |

---

#### TC-55: Three-Stage Pipeline - ls | grep | sort
| Item | Description |
|------|-------------|
| **Goal** | Verify chaining 3 commands |
| **Commands** | `touch a.txt` → `touch b.txt` → `touch a.log` → `ls \| grep txt \| sort` |
| **Expected Output** | `a.txt`, `b.txt` in sorted order |
| **Pass Criteria** | All three pipeline stages work correctly |

---

#### TC-56: Three-Stage Pipeline - cat | grep | wc
| Item | Description |
|------|-------------|
| **Goal** | Verify counting grep matches |
| **Commands** | Create file with multiple lines → `cat file.txt \| grep pattern \| wc -l` |
| **Expected Output** | Count of lines matching pattern |
| **Pass Criteria** | Correct count of matching lines |

---

#### TC-57: Four-Stage Pipeline - find | grep | sort | head
| Item | Description |
|------|-------------|
| **Goal** | Verify long pipeline chain |
| **Commands** | `mkdir -p dir1/sub` → `touch dir1/a.txt` → `touch dir1/sub/b.txt` → `find dir1 \| grep txt \| sort \| head -n 1` |
| **Expected Output** | First matching entry (sorted) |
| **Pass Criteria** | All four stages execute correctly |

---

#### TC-58: Pipeline - find | wc -l
| Item | Description |
|------|-------------|
| **Goal** | Verify counting find results |
| **Commands** | `mkdir testcount` → `touch testcount/f1` → `touch testcount/f2` → `find testcount \| wc -l` |
| **Expected Output** | Number of entries found (e.g., `3` for dir + 2 files) |
| **Pass Criteria** | Correct count of find results |

---

#### TC-59: Pipeline with grep -i
| Item | Description |
|------|-------------|
| **Goal** | Verify case-insensitive grep in pipeline |
| **Commands** | `echo "HELLO" > mix.txt` → `echo "hello" >> mix.txt` → `echo "world" >> mix.txt` → `cat mix.txt \| grep -i hello` |
| **Expected Output** | Both "HELLO" and "hello" lines |
| **Pass Criteria** | Case insensitive matching works in pipeline |

---

#### TC-60: Pipeline - Empty Result
| Item | Description |
|------|-------------|
| **Goal** | Verify pipeline handles no matches gracefully |
| **Commands** | `ls \| grep nonexistent` |
| **Expected Output** | No output (empty result) |
| **Pass Criteria** | No error, just empty output |

---

#### TC-61: Pipeline - head with Default (10 lines)
| Item | Description |
|------|-------------|
| **Goal** | Verify head default is 10 lines |
| **Commands** | Create 15+ line file → `cat bigfile.txt \| head` |
| **Expected Output** | First 10 lines only |
| **Pass Criteria** | Default head limit applied |

---

#### TC-62: Pipeline - tail with Default (10 lines)
| Item | Description |
|------|-------------|
| **Goal** | Verify tail default is 10 lines |
| **Commands** | Create 15+ line file → `cat bigfile.txt \| tail` |
| **Expected Output** | Last 10 lines only |
| **Pass Criteria** | Default tail limit applied |

---

#### TC-63: Pipeline - wc -w (Word Count)
| Item | Description |
|------|-------------|
| **Goal** | Verify wc -w counts words |
| **Commands** | `echo "one two three" > words.txt` → `cat words.txt \| wc -w` |
| **Expected Output** | `3` |
| **Pass Criteria** | Correct word count |

---

#### TC-64: Pipeline - wc -c (Character Count)
| Item | Description |
|------|-------------|
| **Goal** | Verify wc -c counts characters |
| **Commands** | `echo "hello" > chars.txt` → `cat chars.txt \| wc -c` |
| **Expected Output** | `6` (5 chars + newline) |
| **Pass Criteria** | Correct character count |

---

#### TC-65: Complex Pipeline - find | grep | sort | uniq | wc
| Item | Description |
|------|-------------|
| **Goal** | Verify 5-stage pipeline |
| **Commands** | Setup files → `find . \| grep txt \| sort \| uniq \| wc -l` |
| **Expected Output** | Count of unique .txt files |
| **Pass Criteria** | All 5 stages execute and produce correct result |

---

### **PROCESS MANAGEMENT - ADVANCED**

---

#### TC-66: exec foreground - Snake Game
| Item | Description |
|------|-------------|
| **Goal** | Verify foreground exec waits for process |
| **Commands** | `exec snake` → Play game → Press Q to quit |
| **Expected Output** | `[Process started: PID X (foreground)]` → Game runs → `[Process X terminated]` → Shell prompt returns |
| **Pass Criteria** | Shell waits for snake to finish, then returns |

---

#### TC-67: exec background - Clock
| Item | Description |
|------|-------------|
| **Goal** | Verify background exec returns immediately |
| **Commands** | `exec clock &` |
| **Expected Output** | `[Process started: PID X (background)]` → Shell prompt immediately available |
| **Pass Criteria** | Shell doesn't wait, clock runs in background |

---

#### TC-68: Background Process with ps
| Item | Description |
|------|-------------|
| **Goal** | Verify background process visible in ps |
| **Commands** | `exec clock &` → `ps` |
| **Expected Output** | ps shows both shell and clock processes |
| **Pass Criteria** | Multiple processes listed |

---

#### TC-69: Kill Background Process
| Item | Description |
|------|-------------|
| **Goal** | Verify can kill background process |
| **Commands** | `exec clock &` → `ps` (note PID) → `kill <clock_pid>` → `ps` |
| **Expected Output** | Clock process removed from ps listing |
| **Pass Criteria** | Background process terminated |

---

#### TC-70: Multiple Background Processes
| Item | Description |
|------|-------------|
| **Goal** | Verify multiple background processes |
| **Commands** | `exec clock &` → `exec clock &` → `ps` |
| **Expected Output** | ps shows shell + 2 clock processes |
| **Pass Criteria** | Multiple background processes coexist |

---

## Test Execution Checklist

| TC# | Test Name | Result | Notes |
|-----|-----------|--------|-------|
| 01 | pwd basic | ☐ | |
| 02 | ls basic | ☐ | |
| 03 | mkdir single | ☐ | |
| 04 | mkdir nested | ☐ | |
| 05 | cd subdirectory | ☐ | |
| 06 | cd parent (..) | ☐ | |
| 07 | cd absolute path | ☐ | |
| 08 | touch create | ☐ | |
| 09 | echo redirect | ☐ | |
| 10 | echo append | ☐ | |
| 11 | cat display | ☐ | |
| 12 | cp file | ☐ | |
| 13 | cp -r directory | ☐ | |
| 14 | mv rename | ☐ | |
| 15 | rm file | ☐ | |
| 16 | rm -r directory | ☐ | |
| 17 | find recursive | ☐ | |
| 18 | find -name | ☐ | |
| 19 | find -type | ☐ | |
| 20 | grep basic | ☐ | |
| 21 | grep -i case | ☐ | |
| 22 | grep -n lines | ☐ | |
| 23 | whereis | ☐ | |
| 24 | ps list | ☐ | |
| 25 | exec program | ☐ | |
| 26 | kill process | ☐ | |
| 27 | clock uptime | ☐ | |
| 28 | cd nonexistent | ☐ | |
| 29 | cat nonexistent | ☐ | |
| 30 | mkdir exists | ☐ | |
| 31 | rm nonexistent | ☐ | |
| 32 | empty command | ☐ | |
| 33 | invalid command | ☐ | |
| 34 | mkdir no args | ☐ | |
| 35 | cp missing dest | ☐ | |
| 36 | kill invalid pid | ☐ | |
| 37 | kill shell | ☐ | |
| 38 | grep no pattern | ☐ | |
| 39 | exec nonexistent | ☐ | |
| 40 | cat relative path | ☐ | |
| 41 | ls absolute path | ☐ | |
| 42 | multiple cd pwd | ☐ | |
| 43 | clear screen | ☐ | |
| 44 | help list | ☐ | |
| 45 | man page | ☐ | |
| 46 | ls \| grep | ☐ | |
| 47 | cat \| grep | ☐ | |
| 48 | ls \| head | ☐ | |
| 49 | ls \| tail | ☐ | |
| 50 | ls \| wc -l | ☐ | |
| 51 | ls \| wc (all) | ☐ | |
| 52 | ls \| sort | ☐ | |
| 53 | ls \| sort -r | ☐ | |
| 54 | ls \| sort \| uniq | ☐ | |
| 55 | ls \| grep \| sort | ☐ | |
| 56 | cat \| grep \| wc | ☐ | |
| 57 | find \| grep \| sort \| head | ☐ | |
| 58 | find \| wc -l | ☐ | |
| 59 | grep -i pipeline | ☐ | |
| 60 | empty pipeline result | ☐ | |
| 61 | head default | ☐ | |
| 62 | tail default | ☐ | |
| 63 | wc -w | ☐ | |
| 64 | wc -c | ☐ | |
| 65 | 5-stage pipeline | ☐ | |
| 66 | exec foreground | ☐ | |
| 67 | exec background | ☐ | |
| 68 | bg process ps | ☐ | |
| 69 | kill bg process | ☐ | |
| 70 | multiple bg procs | ☐ | |

---

## Quick Test Script (Copy-Paste Sequence)

```
# Basic filesystem setup
pwd
ls
mkdir testdir
ls
cd testdir
pwd

# File operations
touch file1.txt
echo "Hello World" > hello.txt
cat hello.txt
echo "Line 2" >> hello.txt
cat hello.txt

# Copy and move
cp hello.txt copy.txt
cat copy.txt
mv copy.txt renamed.txt
ls
rm file1.txt
ls

# Search operations
cd /
mkdir -p search/sub1/sub2
touch search/file.txt
touch search/sub1/data.log
find search
find search -type d
whereis shell

# Pipeline operations - Basic
touch a.txt
touch b.txt
touch c.log
ls | grep txt
ls | wc -l
ls | sort
ls | sort -r

# Pipeline operations - Multi-stage
ls | grep txt | sort
ls | grep txt | wc -l

# Pipeline operations - head/tail
echo "line1" > big.txt
echo "line2" >> big.txt
echo "line3" >> big.txt
echo "line4" >> big.txt
echo "line5" >> big.txt
cat big.txt | head -n 3
cat big.txt | tail -n 2
cat big.txt | wc

# Process management - Foreground
ps
exec snake
# (Press Q to exit snake)
ps

# Process management - Background
exec clock &
ps
# (Should show both shell and clock running)

# Edge/negative cases
cd nonexistent
cat nofile
mkdir testdir
rm ghostfile
invalidcmd
grep
ls | grep nonexistent

# Cleanup
cd /
rm -rf testdir
rm -rf search
rm -f a.txt b.txt c.log big.txt
ls

# Utilities
help
man ls
clear
```

---

## Summary

- **Total Test Cases**: 70
- **Filesystem Tests**: 23
- **Process Management Tests**: 4  
- **Edge Cases**: 5
- **Negative Cases**: 7
- **Path Handling Tests**: 3
- **Utility Tests**: 3
- **Pipeline Command Tests**: 20
- **Advanced Process Management Tests**: 5

**Priority Areas Covered**:
1. ✅ Filesystem behavior (create, read, write, delete)
2. ✅ Path handling (relative, absolute, parent navigation)
3. ✅ Process management (ps, kill, exec foreground/background)
4. ✅ Error handling for invalid inputs
5. ✅ Pipeline commands (head, tail, wc, sort, uniq, grep)
6. ✅ Multi-stage pipelines (2-5 commands chained)
7. ✅ Background process management
