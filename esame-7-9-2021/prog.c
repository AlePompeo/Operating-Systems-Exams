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
Scrivere un programma che riceva in input tramite argv[] N coppie di stringhe 
con N maggiore o uguale a 1, in cui la prima stringa della coppia indica il 
nome di un file. 
Per ogni coppia di strighe dovra' essere attivato un processo che dovra' creare 
il file associato alla prima delle stringhe della coppia o poi ogni 5 secondi 
dovra' effettuare il controllo su quante volte la seconda delle stringhe della 
coppia compare nel file, riportando il risultato su standard output.
Il main thread del processo originale dovra' leggere lo stream da standard input in 
modo indefinito, e dovra' scrivere i byte letti in uno dei file identificati 
tramite i nomi passati con argv[]. La scelta del file dove scrivere dovra' 
avvenire in modo circolare a partire dal primo file identificato tramite argv[], 
e il cambio del file destinazione dovra' avvenire qualora venga ricevuto il 
segnale SIGINT (o CTRL_C_EVENT nel caso WinAPI).
Se il segnale SIGINT (o CTRL_C_EVENT nel caso WinAPI) colpira' invece uno degli 
altri processi, questo dovra' riportare il contenuto del file che sta gestendo 
su standard output.

In caso non vi sia immissione di dati sullo standard input, l'applicazione 
dovra' utilizzare non piu' del 5% della capacita' di lavoro della CPU.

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

#define MAX_PROC 100

char** filenames; // array di nomi file
char** strings; // array di stringhe da cercare


int N; // numero di coppie (file, stringa)

struct sembuf oper;
int semid;
int *turn;
int ret;

volatile sig_atomic_t sigint_received = 0;
volatile sig_atomic_t current_index = 0;

void sigint_handler() {
	if (N > 0) {
		sigint_received = 1;
	}
}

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

int main(int argc, char** argv){

	if(argc < 3 || (argc % 2) == 0){
		printf("Usage: %s <filename1> <string1> [<filename2> <string2> ... <filenameN> <stringN>]\n", argv[0]);
		return -1;
	}

	N = (argc - 1) / 2;

	//salva le coppie filename/stringa
	filenames = malloc(N * sizeof(char*));
	if(!filenames){
		perror("malloc filenames");
		exit(EXIT_FAILURE);
	}
	strings = malloc(N * sizeof(char*));
	if(!strings){
		perror("malloc strings");
		exit(EXIT_FAILURE);
	}
	for(int i = 0; i < N; i++){
		filenames[i] = argv[1 + 2 * i];
		strings[i] = argv[2 + 2 * i];
	}

	//N turni
    semid = semget(IPC_PRIVATE, N, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    //Inizializzazione
    for (int i = 0; i < N; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
    }

	// Creiamo/tronchiamo i file e prepariamo fork
    for (int i = 0; i < N; i++) {
        pid_t pid = fork();
		if (pid < 0) {
            perror("fork");
            exit(EXIT_FAILURE);
        }
		if (pid == 0) {
			// figlio
			signal(SIGINT, SIG_IGN);
			FILE *f1 = fopen(filenames[i], "w+");
			if (!f1) {
				perror("fopen");
				exit(EXIT_FAILURE);
			}
			fclose(f1);

			while(1) {
				waitTurn(semid, i);
				FILE *f = fopen(filenames[i], "r");
				if (!f) {
					perror("fopen");
					exit(EXIT_FAILURE);
				}
				printf("[PID %ld]: It's my turn to read\n", (long)i);

				// conta occorrenze
				rewind(f);
				char buffer[4096];
				size_t count = 0;
				while (fgets(buffer, sizeof(buffer), f)) {
					char *pos = buffer;
					while ((pos = strstr(pos, strings[i])) != NULL) {
						count++;
						pos += strlen(strings[i]);
					}
				}
				printf("[PID %ld]: The string '%s' occurs %zu times in file '%s'\n", (long)i, strings[i], count, filenames[i]);
				fflush(stdout);

				fclose(f);

				printf("waiting 5 seconds: PID %ld\n", (long)i);
				sleep(5);

				giveTurn(semid, (i + 1) % N);
			}
			exit(0);
        }
	}

	// padre: apre i file, gestisce SIGINT per cambiare destinazione in modo circolare
	{
		FILE **fps = malloc(N * sizeof(FILE*));
		if (!fps) {
			perror("malloc");
			exit(EXIT_FAILURE);
		}

		// apri tutti i file in append
		for (int i = 0; i < N; i++) {
			fps[i] = fopen(filenames[i], "a");
			if (!fps[i]) {
				fprintf(stderr, "fopen(%s) failed: %s\n", filenames[i], strerror(errno));
				// continua comunque; segnaliamo l'errore ma non terminiamo forzatamente
			}
		}

		// installa handler per SIGINT (cambia file target in modo circolare)
		struct sigaction sa;
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = sigint_handler;
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		if (sigaction(SIGINT, &sa, NULL) == -1) {
			fprintf(stderr, "sigaction failed: %s\n", strerror(errno));
		}

		// ciclo di lettura da stdin e scrittura sul file corrente
		char buf[4096];
		while (1) {
			ssize_t r = read(STDIN_FILENO, buf, sizeof(buf));
			if (r == -1) {
				if (errno == EINTR) {
					if (sigint_received) {
						current_index = (current_index + 1) % N;
						sigint_received = 0;
						printf("File di destinazione cambiato a %s\n", filenames[current_index]);
					}
					continue;
				}
				fprintf(stderr, "read error: %s\n", strerror(errno));
				break;
			}
			if (r == 0) break;

			// scrivi solo se hai letto dati
			int idx = (int)current_index;
			FILE *fp = fps[idx];
			if (!fp) {
				fprintf(stderr, "warning: file descriptor for '%s' invalid, skipping\n", filenames[idx]);
				current_index = (current_index + 1) % N;
				continue;
			}
			size_t written = fwrite(buf, 1, r, fp);
			if (written != (size_t)r) {
				fprintf(stderr, "write error on '%s'\n", filenames[idx]);
				current_index = (current_index + 1) % N;
			}
			fflush(fp);
		}

		// chiudi file
		for (int i = 0; i < N; i++) {
			if (fps[i]) fclose(fps[i]);
		}
		free(fps);

	}



	return 0;
}
