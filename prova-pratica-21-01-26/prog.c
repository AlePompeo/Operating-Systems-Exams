/*
Scrivere un programma che riceva in input tramite argv|] i nomi di due diversi file che indicheremo per semplicita' come come F1 ed F2. I due file dovranno essere creati (o troncati se esistenti) al lancio dell'applicazione.
Una volta attivo, il programma dovra' generare due nuovi processi che riferiremo come P1 e P2.
Il processo originale in cui il programma vive verra' invece semplicemente identificato come P.
Il main thread del processo P dovra' leggere stringhe dallo standard input in modo indefinito. Ogni stringa letta S dovrà essere comunicata
sia a P1 che a P2.
Ciascuno dei processi P1 e P2 dovra' verificare la lunghezza della stringa ricevuta e in caso questa sia pari allora P1 dovra'
scrivere S su una nuova linea del file F1, mentre invece se la lunghezza fosse dispari allora P2 dovra' scrivere S su una nuova linea del file F2.
l'ordine di inserimento della linea con la stringa S nel file Fl o nel file F2, deve rispettare l'ordine di acquisizjone delle stringhe da parte del main thread del processo P.
L'applicazione dovra' gestire il segnale SIGINT (o CTRL_C_EVENT nel caso WinAPI) in modo tale che quando il processo P venga colpito esso dovra' contare il numero delle linee presenti nei due file F1 e F2 postando tali valori su standard output.
Invece i processi Pl e P2 dovranno essere insensibili all'arrivo di tale segnalazione.
caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni,
L'applicazione dovra' utilizzare non piu' del 10% della capacita' di lavoro della CPU.
*/

#ifdef Posix_compile
#define _GNU_SOURCE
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
#include <sys/wait.h>

#define MAX_LINE 1024

char *file1, *file2;
int pipe1[2], pipe2fd[2];
int ret;

void sigint_handler(int sig) {
    (void)sig;
    FILE *f1 = fopen(file1, "r");
    FILE *f2 = fopen(file2, "r");
    int count1 = 0, count2 = 0;
    char buf[MAX_LINE];
    if (f1) {
        while (fgets(buf, sizeof(buf), f1)) count1++;
        fclose(f1);
    }
    if (f2) {
        while (fgets(buf, sizeof(buf), f2)) count2++;
        fclose(f2);
    }
    printf("\nNumero linee in %s: %d\n", file1, count1);
    printf("Numero linee in %s: %d\n", file2, count2);
    fflush(stdout);
}

void child_process(int pipefd[2], int is_even, char *filename) {
    // Ignora SIGINT
    struct sigaction sa;
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    close(pipefd[1]); // chiudi lato scrittura
    FILE *f = fopen(filename, "a");
    if (!f) {
        perror("fopen child");
        exit(EXIT_FAILURE);
    }
    char buf[MAX_LINE];
    ssize_t r;
    while ((r = read(pipefd[0], buf, sizeof(buf))) > 0) {
        buf[r] = 0;
        size_t len = strlen(buf);
        if ((is_even && len % 2 == 0) || (!is_even && len % 2 == 1)) {
            fprintf(f, "%s\n", buf);
            fflush(f);
        }
    }
    fclose(f);
    close(pipefd[0]);
    exit(0);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s file1 file2\n", argv[0]);
        return 1;
    }
    file1 = argv[1];
    file2 = argv[2];

    // Crea/tronca i file
    FILE *f1 = fopen(file1, "w");
    FILE *f2 = fopen(file2, "w");
    if (!f1 || !f2) {
        perror("fopen");
        return 1;
    }
    fclose(f1);
    fclose(f2);

    // Crea pipe
    if (pipe(pipe1) == -1 || pipe(pipe2fd) == -1) {
        perror("pipe");
        return 1;
    }

    // Gestore SIGINT nel processo padre
    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);

    // Crea processi figli
    pid_t p1 = fork();
    if (p1 == 0) {
        child_process(pipe1, 1, file1); // P1: pari
    }
    pid_t p2 = fork();
    if (p2 == 0) {
        child_process(pipe2fd, 0, file2); // P2: dispari
    }

    // Processo padre: chiude lato lettura pipe
    close(pipe1[0]);
    close(pipe2fd[0]);

    char line[MAX_LINE];
    while (1) {
        printf("Inserisci una stringa (Ctrl+D per terminare): ");
        fflush(stdout);
        /*
        if (scanf("%1023s", line) != 1)
            break;
        */
        redo:
        ret = scanf("%1023s", line);
        if (ret == EOF && errno == EINTR) {
            perror("scanf");
            exit(-1);
        }
        if(ret == -1) goto redo;
        // Comunica la stringa a entrambi i figli
        write(pipe1[1], line, strlen(line));
        write(pipe2fd[1], line, strlen(line));
        usleep(10000);
    }

    // Chiudi pipe e attendi figli
    close(pipe1[1]);
    close(pipe2fd[1]);
    wait(NULL);
    wait(NULL);
    return 0;
}