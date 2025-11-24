/*
 Small launcher to allow attaching a debugger before starting procsim.

 Usage:
  ./launcher --trace=traces/gcc.100k.trace -r8 -f4 -j1 -k2 -l3

 The launcher will:
  - parse `--trace=...` to find the trace file (default `traces/gcc.100k.trace`)
  - print its PID and create `procsim.pid` with that PID
  - wait for you to attach (press Enter in the terminal or delete/ touch a file)
  - open the trace file, dup it to stdin and exec ./procsim with the remaining args

 This replaces the process image with `procsim`, preserving PID so the debugger stays attached.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>

int main(int argc, char **argv)
{
    const char *trace = "traces/gcc.100k.trace";
    int i, j;

    /* look for --trace=path */
    for (i = 1; i < argc; ++i)
    {
        if (strncmp(argv[i], "--trace=", 8) == 0)
        {
            trace = argv[i] + 8;
            /* remove this arg from argv by shifting remaining args left */
            for (j = i; j < argc - 1; ++j)
                argv[j] = argv[j + 1];
            argv[argc - 1] = NULL;
            argc -= 1;
            break;
        }
    }

    printf("launcher PID %d\n", (int)getpid());
    FILE *pf = fopen("procsim.pid", "w");
    if (pf)
    {
        fprintf(pf, "%d\n", (int)getpid());
        fclose(pf);
    }

    printf("Trace file: %s\n", trace);
    printf("Attach your debugger to PID %d now, then press Enter to continue...\n", (int)getpid());
    /* wait for user to press Enter */
    int c = getchar();
    (void)c;

    int fd = open(trace, O_RDONLY);
    if (fd < 0)
    {
        perror("opening trace file");
        return 1;
    }

    if (dup2(fd, STDIN_FILENO) < 0)
    {
        perror("dup2");
        close(fd);
        return 1;
    }
    close(fd);

    /* set argv[0] to procsim path and exec */
    argv[0] = "./procsim";
    argv[argc] = NULL;

    execv(argv[0], argv);
    perror("execv failed");
    return 1;
}
