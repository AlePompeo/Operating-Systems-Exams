/******************************************************************
Welcome to the Operating System examination

You are editing the '/home/esame/prog.c' file. You cannot remove 
this file, just edit it so as to produce your own program according to
the specification listed below.

In the '/home/esame/'directory you can find a Makefile that you can 
use to compile this program to generate an executable named 'prog' 
in the same directory. Typing 'make posix' you will compile for 
Posix, while typing 'make winapi' you will compile for WinAPI just 
depending on the specific technology you selected to implement the
given specification. Most of the required header files (for either 
Posix or WinAPI compilation) are already included in the head of the
prog.c file you are editing. 

At the end of the examination, the last saved snapshot of this file
will be automatically stored by the system and will be then considered
for the evaluation of your exam. Modifications made to prog.c which are
not saved by you via the editor will not appear in the stored version
of the prog.c file. 
In other words, unsaved changes will not be tracked, so please save 
this file when you think you have finished software development.
You can also modify the Makefile if requesed, since this file will also
be automatically stored together with your program and will be part
of the final data to be evaluated for your exam.

PLEASE BE CAREFUL THAT THE LAST SAVED VERSION OF THE prog.c FILE (and of
the Makfile) WILL BE AUTOMATICALLY STORED WHEN YOU CLOSE YOUR EXAMINATION 
VIA THE CLOSURE CODE YOU RECEIVED, OR WHEN THE TIME YOU HAVE BEEN GRANTED
TO DEVELOP YOUR PROGRAM EXPIRES. 


SPECIFICATION TO BE IMPLEMENTED:
Si sviluppi una applicazione che riceva tramite argv[] la seguente linea di comando

    nome_prog -f file1 [file2] ... [fileN] -s stringa1 [stringa2] ... [stringaN] 
    
indicante N nomi di file (con N > 0) ed N ulteriori stringhe (il numero dei nomi dei 
file specificati deve corrispondere al numero delle stringhe specificate).

L'applicazione dovra' generare N processi figli concorrenti, in cui l'i-esimo di questi 
processi effettuera' la gestione dell'i-esimo dei file identificati tramite argv[].

Tale file dovra' essere rigenerato allo startup dell'applicazione.

Il main thread del processo originale dovra' leggere indefinitamente stringhe da 
standard input e dovra' comparare ogni stringa letta che le N stringhe ricevute in 
input tramite argv[].

Nel caso in cui la stringa letta sia uguale alla i-esima delle N stringhe ricevuta 
in input, questa dovra' essere comunicata all'i-esimo processo figlio in modo che questo 
la possa inserire in una linea del file di cui sta effettuando la gestione. 

Invece, 
se il main thread legge una stringa non uguale ad alcuna delle N stringhe ricevute 
in input, questa stringa dovra essere comunicata a tutti gli N processi figli
attivi, che la dovranno scrivere sui relativi file in una nuova linea.

L'applicazione dovra' gestire il segnale SIGINT (o CTRL_C_EVENT nel caso
WinAPI) in modo tale che quando uno qualsiasi dei processi figli venga colpito 
dovra' riportare il contenuto del file da esso correntemente gestito in un file
con lo stesso nome ma con suffisso "_backup".  Invece il processo originale non dovra'
terminare o eseguire alcuna attivita' in caso di segnalazione.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni, 
l'applicazione dovra' utilizzare non piu' del 5% della capacita' di lavoro della CPU.

*****************************************************************/
#ifdef Posix_compile
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/sem.h>
#include <semaphore.h>
#include <fcntl.h>
#else
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROC 50
#define MAX_LINE 4096

char *child_file = NULL; // variabile globale per il file gestito dal figlio

pthread_mutex_t mutex_stdin = PTHREAD_MUTEX_INITIALIZER;

void sigint_handler(int sig) {
    if (!child_file) return;
    char backup_name[1024];
    snprintf(backup_name, sizeof(backup_name), "%s_backup", child_file);
    FILE *src = fopen(child_file, "r");
    FILE *dst = fopen(backup_name, "w");
    if (src && dst) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
            fwrite(buf, 1, n, dst);
        }
        fclose(src);
        fclose(dst);
    }
}

int main(int argc, char** argv){
    int i, fi = -1, si = -1;

    if (argc < 5) {
        fprintf(stderr, "Usage: %s -f file1 [file2 ...] -s str1 [str2 ...]\n", argv[0]);
        exit(1);
    }

    for (i = 1; i < argc; ++i) {
        if (fi == -1 && strcmp(argv[i], "-f") == 0) fi = i;
        else if (si == -1 && strcmp(argv[i], "-s") == 0) si = i;
    }

    if (fi == -1 || si == -1 || fi > si) {
        fprintf(stderr, "Error: both -f and -s must be present and -f must precede -s\n");
        exit(1);
    }

    int nfiles = si - (fi + 1);
    int nstrings = argc - (si + 1);

    if (nfiles <= 0 || nstrings <= 0 || nfiles != nstrings) {
        fprintf(stderr, "Error: number of files (%d) must be equal to number of strings (%d) and > 0\n", nfiles, nstrings);
        exit(1);
    }

    char **files = malloc(nfiles * sizeof(char *));
    char **strings = malloc(nstrings * sizeof(char *));
    if (!files || !strings) {
        perror("malloc");
        exit(1);
    }

    for (i = 0; i < nfiles; ++i) files[i] = argv[fi + 1 + i];
    for (i = 0; i < nstrings; ++i) strings[i] = argv[si + 1 + i];

    int N = nfiles;

    int pipes[MAX_PROC][2];
    for (int i = 0; i < N; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            exit(EXIT_FAILURE);
        }
    }

    struct sigaction sa_ignore;
    sa_ignore.sa_handler = SIG_IGN;
    sigemptyset(&sa_ignore.sa_mask);
    sa_ignore.sa_flags = 0;
    sigaction(SIGINT, &sa_ignore, NULL);

	pid_t pids[MAX_PROC];
    for (int i = 0; i < N; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            // child process
            child_file = files[i];

            struct sigaction sa;
            sa.sa_handler = sigint_handler;
            sigemptyset(&sa.sa_mask);
            sa.sa_flags = SA_RESTART;
            sigaction(SIGINT, &sa, NULL);

            FILE *f = fopen(files[i], "w+");
            if (!f) { 
				perror("fopen child"); 
				exit(EXIT_FAILURE); 
			}
            char buf[MAX_LINE];
            ssize_t r;
            while (1) {
                r = read(pipes[i][0], buf, sizeof(buf));
                if (r == -1 && errno == EINTR) continue; // retry se interrotto da segnale
                if (r <= 0) break;
                fprintf(f, "%s\n", buf);
                fflush(f);
            }
            fclose(f);
            exit(0);
        } else if (pid > 0) {
            pids[i] = pid;
        } else {
            perror("fork");
            exit(EXIT_FAILURE);
        }
    }  

    // --- padre ---
    char buffer[MAX_LINE];
	while (1) {
retry_lock:
        if(pthread_mutex_lock(&mutex_stdin) != 0) {
            if(errno == EINTR) goto retry_lock;
            perror("pthread_mutex_lock");
            exit(EXIT_FAILURE);
        }
        if (fgets(buffer, sizeof(buffer), stdin) != NULL) {

            buffer[strcspn(buffer, "\n")] = '\0';
            if (feof(stdin)) {
                break;
            }
            printf("[Thread main]: Read line: %s\n", buffer);
            
            // check if buffer matches any string
            int matched = 0;
            for (int j = 0; j < N; j++) {
                if (strcmp(buffer, strings[j]) == 0) {
                    // send to process j
                    printf("[Thread main]: Sending to process %d\n", j);
                    write(pipes[j][1], buffer, strlen(buffer)+1);
                    matched = 1;
                    break;
                }
            }
            if (!matched) {
                // send to all processes
                printf("[Thread main]: Sending to all processes\n");
                for (int j = 0; j < N; j++) write(pipes[j][1], buffer, strlen(buffer)+1);
            }
        }else {
retry_unlock:         
            if(pthread_mutex_unlock(&mutex_stdin) != 0) {
                if(errno == EINTR) goto retry_unlock;
                perror("pthread_mutex_unlock stdin");
                exit(EXIT_FAILURE);
            }   
            if (errno != 0) {
                fprintf(stderr, "fgets error: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
            }
            continue;
        }
retry_unlock1:         
        if(pthread_mutex_unlock(&mutex_stdin) != 0) {
                if(errno == EINTR) goto retry_unlock1;
                perror("pthread_mutex_unlock stdin");
                exit(EXIT_FAILURE);
        } 
    }
	return 0;
}
