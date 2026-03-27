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
Scrivere un programma che riceva in input tramite argv[] i nomi di N file,
con N magiore o uguale a 1. L'applicazione dovrà controllare che i nomi dei 
file siano diversi tra di loro.
I file dovranno essere creati oppure troncati se esistenti.
Per ogniuno dei file dovra' essere attivato un nuovo processo, che indicheremo
con Pi, che gestirà il contenuto del file. 
Tutti i processi Pi leggeranno linee di caratteri da standard input, se la linea
letta ha una lunghezza (incluso il terminatore di linea) inferiore oppure 
uguale a 10 caratteri essa dovra' essere scritta all'interno del file gestito
al processo Pi lettore. Altrimenti la linea dovrà essere comunicata al processo
parent il quale la riporterà sullo standard output.

L'applicazione dovrà essere in grado di gestire il segnale SIGINT 
(o CTRL_C_EVENT nel caso WinAPI) in modo tale che ogni processo che 
verrà colpito riporti su standard output il contenuto corrente di tutti
i file che erano stati specificati in argv[], seguendo l'ordine tramite cui
i nomi dei file erano presenti negli argomenti forniti all'applicazione.
In ogni caso, nessuno dei processi dovrà terminare la sua esecuzione in caso di arrivo
della segnalazione.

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

#define MAX_LEN 1024
#define MAX_PROC 50

static int           N;           // numero di file / thread
static char       **filenames;    // array dei nomi di file

struct sembuf oper;
int semid;
pthread_mutex_t mutex_atomic = PTHREAD_MUTEX_INITIALIZER;

int *turn;
int ret;

void waitTurn(int semid, int turno) {
    oper.sem_num = turno;
    oper.sem_op = -1;  // aspetta il turno
    oper.sem_flg = 0;

redo1:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
		printf("semop error (1)\n");
		exit(-1);
	}
	if (ret == -1) goto redo1;
}

void giveTurn(int semid, int nextTurno) {
    oper.sem_num = nextTurno;
    oper.sem_op = 1;  // assegna il turno al prossimo
    oper.sem_flg = 0;

redo2:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
		printf("semop error (1)\n");
		exit(-1);
	}
	if (ret == -1) goto redo2;
}

volatile sig_atomic_t sigint_received = 0;

void dump_all_files() {
	sigint_received = 0; // Reset del flag

	pthread_mutex_lock(&mutex_atomic);
	for (int i = 0; i < N; i++) {
		FILE *f = fopen(filenames[i], "r");
		if (!f) {
			perror("fopen dump_all_files");
			continue;
		}
		printf("---- %s ----\n", filenames[i]);
		char buf[512];
		while (fgets(buf, sizeof(buf), f)) {
			fputs(buf, stdout);
		}
		fclose(f);
	}
	fflush(stdout);
	pthread_mutex_unlock(&mutex_atomic);
}

static void handle_sigint(int sig) {
	(void) sig;
	printf("\nRicevuto segnale SIGINT, stampo i file:\n");
	sigint_received = 1; // Flag per indicare che il segnale SIGINT è stato ricevuto
	dump_all_files();
}

int main(int argc, char** argv){
    if (argc < 2) {
        fprintf(stderr, "Usage: %s file1 [file2...]\n", argv[0]);
        return EXIT_FAILURE;
    }
    N = argc - 1;
    filenames = &argv[1];

    // verifica unicità nomi
    for (int i = 0; i < N; i++) {
        for (int j = i+1; j < N; j++) {
            if (strcmp(filenames[i], filenames[j]) == 0) {
                fprintf(stderr, "Error: duplicate filename '%s'\n", filenames[i]);
                return EXIT_FAILURE;
            }
		}
	}

	signal(SIGINT, handle_sigint);

	//N turni
    semid = semget(IPC_PRIVATE, N+1, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    //Inizializzazione
    for (int i = 0; i < N+1; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
    }

	// Alloca turn in memoria condivisa
    turn = mmap(NULL, sizeof(int), PROT_READ | PROT_WRITE,
                MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (turn == MAP_FAILED) {
        perror("mmap turn");
        exit(EXIT_FAILURE);
    }
    *turn = 0;

	// Alloca buffer condiviso per comunicazione padre-figlio
	char (*shared_buffer)[256] = mmap(NULL, MAX_LEN * 256, PROT_READ | PROT_WRITE,
									   MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (shared_buffer == MAP_FAILED) {
		perror("mmap shared_buffer");
		exit(EXIT_FAILURE);
	}
	memset(shared_buffer, 0, MAX_LEN * 256);

    // Creiamo/tronchiamo i file e prepariamo fork
	pid_t pids[MAX_PROC];
    for (int i = 0; i < N; i++) {

        pid_t pid = fork();
        if (pid == 0) {
			// figlio
			signal(SIGINT, SIG_IGN);
			long me = i;
			char buffer[MAX_LEN];
			
			while (1) {
				waitTurn(semid, me);
				printf("[PID %ld]: It's my turn to read\n", me);
			
				if (fgets(buffer, sizeof(buffer), stdin) != NULL) {
					buffer[strcspn(buffer, "\n")] = '\0';
					if (feof(stdin)) {
						break;
					}
					printf("[PID %ld]: Read line: %s\n", me, buffer);
					fflush(stdout);

					FILE *fout = fopen(filenames[i], "a+");
            		if (!fout) { 
						perror("fopen child"); 
						exit(EXIT_FAILURE); 
					}
					// se la linea è corta la scrivo nel file
					if (strlen(buffer) <= 10) {
						if(write(fileno(fout), buffer, strlen(buffer)) == -1 || write(fileno(fout), "\n", 1) == -1) {
							fprintf(stderr, "write error on %s: %s\n", filenames[me], strerror(errno));
							exit(EXIT_FAILURE);
						}
					} else {
						// comunico la stringa al padre
						*turn = me;
						strncpy(shared_buffer[me], buffer, 256);
						giveTurn(semid, N); // sblocca il padre
						fclose(fout);
						continue;
					}
					fclose(fout);

					giveTurn(semid, (me+1)%N);
				} else {
					if (errno != 0) {
						fprintf(stderr, "fgets error: %s\n", strerror(errno));
						exit(EXIT_FAILURE);
					}
					giveTurn(semid, (me+1)%N);
				}
			}

            exit(0);
        } else if (pid > 0) {
            pids[i] = pid;
        } else {
            perror("fork");
            exit(EXIT_FAILURE);
        }
    }

	// --- padre ---
	while (1) {
		waitTurn(semid, N);  // aspetta il suo turno
		printf("[MAIN] It's my turn to check children\n");
		for (int j = 0; j < MAX_LEN; j++) {
			// controllo se qualche figlio ha scritto una stringa lunga
			for (int i = 0; i < N; i++) {
				if (strlen(shared_buffer[i]) > 10) {
					printf("From file %s: %s\n", filenames[i], shared_buffer[i]);
					fflush(stdout);
					memset(shared_buffer[i], 0, 256); // reset buffer
				}
			}
		}
		if (sigint_received) {
			dump_all_files();
		}
		giveTurn(semid, *turn);
	}

	// termina i figli
    for (int i = 0; i < N; i++) {
        kill(pids[i], SIGKILL);
    }

	return 0;
}
