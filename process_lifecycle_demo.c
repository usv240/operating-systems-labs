#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <string.h>

/*
    Process Lifecycle Demo (POSIX)
    --------------------------------
    This single file shows a few core ideas of UNIX-like process management:
      - Creating a new process with fork()
      - Replacing a process image with exec*()
      - Waiting for children with wait()/waitpid()
      - I/O blocking on read()
      - Basic output redirection via file descriptors
      - A tiny “scheduler-ish” simulation using sleep()

    Heads-up:
      - This is for macOS/Linux or any POSIX system. It uses unistd.h, fork(), etc.
      - "ls" is used in exec demos, which is available on macOS/Linux.

    Handy function signatures you’ll see here:
      pid_t fork(void);
      int execvp(const char *file, char *const argv[]);
      pid_t waitpid(pid_t pid, int *wstatus, int options);
      ssize_t read(int fd, void *buf, size_t count);
      int open(const char *pathname, int flags, mode_t mode);
      int close(int fd);

    Tip: compile with something like (on macOS/Linux):
      gcc -Wall -Wextra -O2 process_lifecycle_demo.c -o process_lifecycle_demo
*/

// ---------- Function Declarations ----------
void demo_fork_wait();
void demo_exec();
void demo_io_block();
void demo_redirection();
void demo_scheduler_sim();

// ---------- Main Menu ----------
/*
        main()
        ------
        A tiny text menu that lets you run each demo.

        Flow:
            - Prints a menu in a loop.
            - Reads a number with scanf("%d", &choice) and eats the trailing newline with getchar().
            - Switches on the choice and calls the corresponding demo.
            - choice==0 exits the program via exit(0).

        Notes:
            - scanf leaves the newline from hitting Enter in stdin; getchar() consumes it so
                the next input (if any) isn’t surprised by an immediate newline.
            - In a more robust menu, you’d validate input and handle EOF or non-numeric cases.
*/
int main() {
    int choice;

    while (1) {
        printf("\n============================\n");
        printf("  PROCESS LIFECYCLE DEMOS  \n");
        printf("============================\n");
        printf("1. Fork & Wait demo\n");
        printf("2. Exec demo\n");
        printf("3. I/O Blocking demo\n");
        printf("4. Output Redirection demo\n");
        printf("5. Simple Scheduler Simulation\n");
        printf("0. Exit\n");
        printf("----------------------------\n");
        printf("Enter your choice: ");
        // scanf is fine here for a quick demo; we follow it with getchar()
        // so the leftover newline doesn’t bleed into subsequent reads.
        // In a production CLI you’d want more robust input handling.
        scanf("%d", &choice);
        getchar(); // consume trailing newline from stdin

        switch (choice) {
            case 1: demo_fork_wait(); break;
            case 2: demo_exec(); break;
            case 3: demo_io_block(); break;
            case 4: demo_redirection(); break;
            case 5: demo_scheduler_sim(); break;
            case 0: exit(0);
            default: printf("Invalid choice!\n");
        }
    }
    return 0;
}

// ---------- 1️⃣ Fork & Wait ----------
/*
        demo_fork_wait()
        -----------------
        Purpose: Show how a parent creates a child with fork(), and then waits for it
                         with waitpid(), decoding the child’s exit status.

        What happens:
            - Parent prints its own PID.
            - fork() duplicates the current process:
                    • In the parent: returns child’s PID (>0)
                    • In the child: returns 0
                    • On failure: returns -1 (no child created)
            - Child prints its PID and parent PID (PPID), sleeps for 2 seconds, and exits(0).
            - Parent waits for that specific child (rc) using waitpid(rc, &status, 0) and
                reports whether it exited normally (with code) or due to a signal.

        Syntax reminders:
            pid_t fork(void);
            pid_t waitpid(pid_t pid, int *wstatus, int options);
            int   WIFEXITED(int status);   // nonzero if child exited via exit() or return
            int   WEXITSTATUS(int status); // child’s exit code (valid iff WIFEXITED)
            int   WIFSIGNALED(int status); // nonzero if child was killed by a signal
            int   WTERMSIG(int status);    // signal number (valid iff WIFSIGNALED)

        Gotchas:
            - Always check fork() < 0 for errors.
            - If the parent never calls wait()/waitpid(), the child becomes a zombie until reaped.
*/
void demo_fork_wait() {
    printf("\n--- Fork & Wait Demo ---\n");
    printf("[Parent] PID: %d\n", getpid());

    // fork(): parent gets child PID (> 0), child gets 0, and on error returns -1
    int rc = fork();
    if (rc < 0) {
        perror("fork failed");
        exit(1);
    } else if (rc == 0) {
        // Child branch: rc == 0
        printf("[Child] PID: %d | PPID: %d\n", getpid(), getppid());
        sleep(2); // pretend to do a bit of work
        printf("[Child] Done!\n");
        exit(0);
    } else {
        // Parent branch: rc is the child’s PID
        printf("[Parent] Waiting for child %d...\n", rc);
        int status = 0;
        // waitpid(pid, &status, 0) waits for that specific child and fills status.
        // Use macros to decode it nicely.
        waitpid(rc, &status, 0);
        if (WIFEXITED(status)) {
            printf("[Parent] Child %d exited with status %d.\n", rc, WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            printf("[Parent] Child %d was terminated by signal %d.\n", rc, WTERMSIG(status));
        } else {
            printf("[Parent] Child %d finished (status=0x%x).\n", rc, status);
        }
    }
}

// ---------- 2️⃣ Exec ----------
/*
        demo_exec()
        -----------
        Purpose: Show how a child process replaces its program image with another
                         program using execvp().

        What happens:
            - We fork().
            - In the child, we call execvp("ls", ["ls", "-l", NULL]).
                If execvp() succeeds, the child’s code and data are replaced by /bin/ls.
                If it returns, that means it failed; we print perror and exit.
            - The parent waits for the child to finish and reports completion.

        Syntax reminders:
            int execvp(const char *file, char *const argv[]);
                • Searches PATH for "file".
                • argv must be NULL-terminated; argv[0] is conventionally the program name.

        Gotchas:
            - After a successful exec*, none of the code after it runs in that process.
            - If PATH is missing or the program isn’t found, execvp() fails and sets errno.
*/
void demo_exec() {
    printf("\n--- Exec Demo ---\n");
    int rc = fork();

    if (rc < 0) {
        perror("fork failed");
        exit(1);
    } else if (rc == 0) {
        // Child replaces its image with the `ls -l` program.
        // execvp(file, argv) only returns on failure.
        printf("[Child] Executing 'ls -l'...\n");
        char *args[] = {"ls", "-l", NULL};
                execvp(args[0], args); // on success, this call does not return
        // If we’re still here, exec failed.
        perror("exec failed");
        exit(1);
    } else {
        // Parent waits for the child that exec’d.
        wait(NULL);
        printf("[Parent] Child completed exec.\n");
    }
}

// ---------- 3️⃣ I/O Blocking ----------
/*
        demo_io_block()
        ----------------
        Purpose: Show that read() on a blocking file descriptor (stdin) will wait
                         until data is available (or EOF).

        What happens:
            - Prompts for input and calls read(STDIN_FILENO, buffer, size-1).
            - read() blocks until the user types and presses Enter (or until EOF).
            - We NUL-terminate the bytes read so that it’s safe to print with %s.

        Syntax reminders:
            ssize_t read(int fd, void *buf, size_t count);
                • Returns number of bytes read, 0 for EOF, or -1 on error and sets errno.

        Tips:
            - If you want line-buffered input with automatic NUL-termination, fgets() is easier.
            - Using read() here is intentional to show the lower-level, unbuffered call.
*/
void demo_io_block() {
    printf("\n--- I/O Blocking Demo ---\n");
    printf("[PID %d] Waiting for input... (type something, then press Enter)\n", getpid());

    // Using the low-level POSIX read() on STDIN (fd 0).
    // read() blocks by default until there is data available or EOF.
    // We keep one byte for the NUL terminator to safely print as %s.
    char buffer[100];
    ssize_t n = read(STDIN_FILENO, buffer, sizeof(buffer) - 1);
    if (n < 0) {
        perror("read");
        return;
    }
    buffer[n] = '\0';
    printf("[PID %d] Received: %s\n", getpid(), buffer);
}

// ---------- 4️⃣ Output Redirection ----------
/*
        demo_redirection()
        -------------------
        Purpose: Demonstrate basic stdout redirection using file descriptors.

        What happens:
            - We fork().
            - In the child, we close(STDOUT_FILENO) which frees fd 1.
            - We open("out.txt", O_CREAT|O_WRONLY|O_TRUNC, 0644). The kernel hands us the
                lowest available fd; since 1 is free, this open returns fd 1.
            - We execvp("ls", ["ls", "-l", NULL]); the child’s stdout now points to the file.
            - Parent waits, then tells you the output went into out.txt.

        Syntax reminders:
            int open(const char *path, int flags, mode_t mode);
                • O_CREAT creates the file if missing; pass a mode like 0644.
                • Returns a non-negative file descriptor on success, -1 on error.

        Alternatives:
            - dup2(new_fd, STDOUT_FILENO) is another common way to redirect without closing first.
*/
void demo_redirection() {
    printf("\n--- Output Redirection Demo ---\n");
    int rc = fork();

    if (rc < 0) {
        perror("fork failed");
        exit(1);
    } else if (rc == 0) {
        // Redirect child’s stdout to a file using file descriptor rules.
        // Close fd 1 (STDOUT_FILENO). The next open() will reuse the lowest
        // available fd, which should now be 1, so anything the child writes
        // to stdout goes into out.txt.
        close(STDOUT_FILENO);
        if (open("out.txt", O_CREAT | O_WRONLY | O_TRUNC, 0644) < 0) {
            perror("open out.txt");
            exit(1);
        }

        char *args[] = {"ls", "-l", NULL};
        execvp(args[0], args);
        perror("exec failed");
        exit(1);
    } else {
        wait(NULL);
        printf("[Parent] Output saved in 'out.txt'.\n");
    }
}

// ---------- 5️⃣ Simple Scheduler Simulation ----------
/*
    demo_scheduler_sim()
    --------------------
    Purpose: Simulate a few independent “tasks” (child processes) doing short
             bursts of work so you can see interleaving when the scheduler runs.

    What happens:
      - Loop 3 times; each iteration fork()s a child.
      - Each child prints a few work cycles with sleep(1) in between, then exit(0).
      - The parent waits for 3 children total and then reports completion.

    Why exit(0) in the child?
      - Without exit() (or _exit()), a child would continue running code after
        the loop and could accidentally fork more children or re-enter parent code.

    Notes:
      - This isn’t a real scheduler; the OS decides when each process runs.
      - Running this a few times may show different interleavings.
*/
void demo_scheduler_sim() {
    printf("\n--- Scheduler Simulation ---\n");
    int i;
    for (i = 0; i < 3; i++) {
        // Spin up a few children that “do work” by printing and sleeping.
        int rc = fork();
        if (rc == 0) {
            printf("[Child %d] PID: %d doing work...\n", i + 1, getpid());
            for (int j = 0; j < 3; j++) {
                printf("[Child %d] Work cycle %d\n", i + 1, j + 1);
                sleep(1);
            }
            printf("[Child %d] Done.\n", i + 1);
            exit(0);
        }
    }
    // Parent waits for all children to complete.
    for (i = 0; i < 3; i++) wait(NULL);
    printf("[Parent] All child processes completed.\n");
}
